// Effet "RER E" : tableau de bord du prochain train à Rosa Parks (sens Nanterre-La-Folie).
//
//   ligne  0     : vide (le pixel gris en (8,0) = données anciennes ou erreur récente)
//   lignes 1-5   : minutes avant le prochain train atteignable (horaire temps réel,
//                  arrondi vers le bas), couleur = statut du train
//   ligne  6     : vide
//   ligne  7     : retard du train principal, 1 point jaune par minute (depuis la gauche)
//   ligne  8     : vide
//   ligne  9     : radar des 18 prochaines minutes (1 pixel = 2 min, gauche = maintenant)
//
// Un seul code couleur, pour le chiffre comme pour le radar :
//   vert = à l'heure, jaune = retardé, rouge clignotant = annulé (radar seulement :
//   le chiffre saute les trains annulés), gris = trop tard pour l'atteindre.
// La pulsation du chiffre (sous 5 min) indique l'urgence ; le violet est réservé
// aux codes d'erreur.

#include "../log.h"
#include "secrets.h"
#include "effects.h"
#include "../matrix.h"
#include "../text.h"

#include <ArduinoJson.h>
#include <time.h>

#include <WiFi.h>
#include "../tls13.h"

namespace {

// ---------------------------------------------------------------------------
//  Réglages
// ---------------------------------------------------------------------------
constexpr uint16_t WALK_SECONDS = 120;             // temps de marche jusqu'au quai
constexpr uint16_t PULSE_BELOW_SECONDS = 300;      // le chiffre pulse sous 5 min (0 = jamais)
constexpr uint16_t RADAR_SECONDS_PER_PIXEL = 120;  // 9 pixels = 18 minutes
constexpr uint8_t DIGITS_ROW = 1;                  // chiffres : lignes 1 à 5
constexpr uint8_t DELAY_ROW = 7;                   // retard : 1 point jaune par minute
constexpr uint8_t RADAR_ROW = 9;

const CRGB COLOR_ON_TIME = CRGB::Green;
const CRGB COLOR_DELAYED = CRGB(255, 190, 0);
const CRGB COLOR_CANCELLED = CRGB::Red;
const CRGB COLOR_MISSED = CRGB(90, 90, 90);
const CRGB COLOR_ERROR = CRGB(150, 0, 255);        // violet : réservé aux codes d'erreur

constexpr uint8_t NIGHT_START_HOUR = 23;           // atténuation de 23h à 6h
constexpr uint8_t NIGHT_END_HOUR = 6;
constexpr uint8_t NIGHT_SCALE = 60;                // 0..255

constexpr uint32_t STALE_WARN_MS = 180000UL;       // pixel gris si données > 3 min
constexpr uint32_t STALE_MAX_MS = 300000UL;        // au-delà : on affiche le code d'erreur

constexpr uint8_t MAX_TRAINS = 8;

// ---------------------------------------------------------------------------
//  Utilitaires
// ---------------------------------------------------------------------------

// Parse "2026-12-09T16:09:50.000Z" en epoch UTC, par calcul direct
// (pas de mktime : pas besoin de jongler avec le fuseau horaire).
time_t parseIsoUtc(const char* iso) {
    int y, m, d, hh, mm, ss;
    if (!iso || sscanf(iso, "%d-%d-%dT%d:%d:%d", &y, &m, &d, &hh, &mm, &ss) != 6) return 0;
    y -= (m <= 2);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    const long days = (long)era * 146097L + (long)doe - 719468L;
    return (time_t)(days * 86400L + hh * 3600L + mm * 60L + ss);
}

// ---------------------------------------------------------------------------
// Codes d'erreur affichés à l'écran (2 chiffres : dizaine en haut, unité en bas,
// violet clignotant). 0 = pas d'erreur.
//   10 heure (NTP) non synchronisée      11 WiFi déconnecté
//   20 connexion TCP impossible          21 négociation TLS 1.3 échouée
//   22 mémoire insuffisante (TLS)        23 envoi de la requête échoué
//   24 résolution DNS impossible
//   30 pas de réponse (timeout)          31 token refusé (HTTP 401/403)
//   32 trop de requêtes (HTTP 429)       33 erreur serveur (HTTP 5xx)
//   34 autre erreur HTTP                 35 réponse vide
//   40 JSON illisible                    41 aucun passage annoncé à la gare
//   42 aucun train vers la destination   43 horaires absents ou déjà passés
//   44 PRIM signale une erreur (Status)  45 JSON trop gros (mémoire)
// Les codes 41-43 ne sont pas de vraies pannes (ex. fin de service la nuit) :
// l'écran affiche alors "--" au lieu du code.
// ---------------------------------------------------------------------------
enum ErrCode : uint8_t {
    ERR_NONE = 0,
    ERR_NTP = 10, ERR_WIFI = 11,
    ERR_TCP = 20, ERR_TLS = 21, ERR_TLS_MEM = 22, ERR_ENVOI = 23, ERR_DNS = 24,
    ERR_TIMEOUT = 30, ERR_TOKEN = 31, ERR_RATE = 32, ERR_SERVEUR = 33, ERR_HTTP = 34, ERR_VIDE = 35,
    ERR_JSON = 40, ERR_AUCUN_PASSAGE = 41, ERR_AUCUNE_DEST = 42, ERR_HORAIRES = 43,
    ERR_STATUS = 44, ERR_JSON_MEM = 45,
};

uint8_t errCode = ERR_NONE;

bool isEmptyCode(uint8_t c) {
    return c == ERR_AUCUN_PASSAGE || c == ERR_AUCUNE_DEST || c == ERR_HORAIRES;
}

// ---------------------------------------------------------------------------
//  Données : les prochains trains, triés par heure de départ
// ---------------------------------------------------------------------------
struct Train {
    time_t dep;    // départ prévu (temps réel)
    time_t aimed;  // départ théorique (0 si absent)
    bool cancelled;
};

Train trains[MAX_TRAINS];
uint8_t trainCount = 0;
uint32_t lastOkMs = 0;    // dernière réponse PRIM exploitable (0 = jamais)

void commit(const Train* tmp, uint8_t n) {
    for (uint8_t i = 0; i < n; i++) trains[i] = tmp[i];
    trainCount = n;
    lastOkMs = millis();
}

// Lit le JSON en flux depuis la connexion TLS (la réponse peut dépasser 80 Ko :
// impossible à stocker dans un String). En cas d'erreur, positionne errCode et
// GARDE les anciennes données (affichées avec un pixel "périmé").
void readTrains(Stream& in, const char* targetDestinationSubstring) {
    // La réponse SIRI est imbriquée sur 11 niveaux : on relève la limite
    // d'ArduinoJson (10 par défaut) et on filtre pour économiser la mémoire.
    JsonDocument filter;
    JsonObject f = filter["Siri"]["ServiceDelivery"]["StopMonitoringDelivery"][0].to<JsonObject>();
    f["Status"] = true;
    JsonObject fv = f["MonitoredStopVisit"][0].to<JsonObject>()["MonitoredVehicleJourney"].to<JsonObject>();
    fv["DestinationName"][0]["value"] = true;
    fv["MonitoredCall"]["ExpectedDepartureTime"] = true;
    fv["MonitoredCall"]["AimedDepartureTime"] = true;
    fv["MonitoredCall"]["DepartureStatus"] = true;

    JsonDocument doc;
    const DeserializationError err = deserializeJson(
        doc, in, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(20));
    if (err == DeserializationError::NoMemory) {
        Log.println("[PRIM] JSON : mémoire insuffisante");
        errCode = ERR_JSON_MEM;
        return;
    }
    if (err == DeserializationError::EmptyInput) {
        Log.println("[PRIM] corps de réponse vide");
        errCode = ERR_VIDE;
        return;
    }
    if (err != DeserializationError::Ok) {
        Log.printf("[PRIM] JSON illisible : %s\n", err.c_str());
        errCode = ERR_JSON;
        return;
    }

    JsonObject delivery = doc["Siri"]["ServiceDelivery"]["StopMonitoringDelivery"][0];
    const char* status = delivery["Status"] | "true";
    if (strcmp(status, "false") == 0) {
        Log.println("[PRIM] Status=false dans la réponse");
        errCode = ERR_STATUS;
        return;
    }

    JsonArray visits = delivery["MonitoredStopVisit"];
    if (visits.isNull() || visits.size() == 0) {
        Log.println("[PRIM] aucun passage annoncé");
        commit(nullptr, 0);
        errCode = ERR_AUCUN_PASSAGE;
        return;
    }

    const time_t now = time(nullptr);
    Train tmp[MAX_TRAINS];
    uint8_t n = 0;
    uint8_t live = 0;   // trains non annulés
    int matching = 0;

    for (JsonObject visit : visits) {
        JsonObject mvj = visit["MonitoredVehicleJourney"];
        const char* dest = mvj["DestinationName"][0]["value"] | "";
        if (targetDestinationSubstring && targetDestinationSubstring[0] != '\0') {
            if (strstr(dest, targetDestinationSubstring) == nullptr) continue;
        }
        matching++;

        JsonObject call = mvj["MonitoredCall"];
        const char* expectedStr = call["ExpectedDepartureTime"] | "";
        const char* aimedStr = call["AimedDepartureTime"] | "";
        const time_t aimed = parseIsoUtc(aimedStr);
        const time_t dep = parseIsoUtc(expectedStr[0] ? expectedStr : aimedStr);
        if (dep <= 0) continue;

        if (dep < now) continue;  // déjà parti
        // Les trains annulés restent dans la liste (affichés sur le radar)
        const bool cancelled = strcmp(call["DepartureStatus"] | "", "cancelled") == 0;

        // Insertion triée, on garde les MAX_TRAINS plus proches
        if (n == MAX_TRAINS && dep >= tmp[n - 1].dep) continue;
        uint8_t i = (n < MAX_TRAINS) ? n++ : n - 1;
        while (i > 0 && tmp[i - 1].dep > dep) {
            tmp[i] = tmp[i - 1];
            i--;
        }
        tmp[i] = {dep, aimed, cancelled};
    }

    for (uint8_t i = 0; i < n; i++) {
        if (!tmp[i].cancelled) live++;
    }
    commit(tmp, n);
    if (matching == 0) {
        Log.printf("[PRIM] %d passages, aucun vers \"%s\"\n", (int)visits.size(), targetDestinationSubstring);
        errCode = ERR_AUCUNE_DEST;
    } else if (live == 0) {
        Log.printf("[PRIM] %d trains vers la destination mais horaires absents/passés/annulés\n", matching);
        errCode = ERR_HORAIRES;
    } else {
        errCode = ERR_NONE;
    }
}

static const char* STOP_AREA_ROSA_PARKS = "STIF:StopArea:SP:58498:";
// Sens Nanterre-La-Folie
static const char* TARGET_DESTINATION = "Nanterre-La-Folie";

// Ouvre la connexion, envoie la requête GET et se positionne au début du corps
// JSON (statut HTTP vérifié, en-têtes sautés). Renvoie false et positionne
// errCode en cas d'erreur. PRIM n'accepte que le TLS 1.3 : on passe par notre
// client wolfSSL (Tls13) et une requête HTTP/1.0 écrite à la main (pas de
// réponse "chunked"). Le corps est ensuite lu en flux depuis `tls`.
bool ouvrirReponseRosaParks(Tls13& tls) {
    if (WiFi.status() != WL_CONNECTED) {
        Log.println("[PRIM] WiFi déconnecté");
        errCode = ERR_WIFI;
        return false;
    }

    // wolfSSL a besoin d'environ 40-50 Ko de tas pour la négociation
    const uint32_t libre = ESP.getFreeHeap();
    Log.printf("[PRIM] tas libre : %u octets (plus grand bloc : %u)\n", libre, ESP.getMaxAllocHeap());
    if (ESP.getMaxAllocHeap() < 30000) {
        errCode = ERR_TLS_MEM;
        return false;
    }

    static const char* HOTE = "prim.iledefrance-mobilites.fr";
    // if (!tls.ouvrir(HOTE)) {
    
    // 104.18.32.19 : adresse Cloudflare de PRIM, utilisée seulement si le DNS est en panne
    if (!tls.ouvrir(HOTE, 443, "104.18.32.19")) {
        switch (tls.echec) {
            case Tls13::DNS:         errCode = ERR_DNS; break;
            case Tls13::TCP:         errCode = ERR_TCP; break;
            case Tls13::MEMOIRE:     errCode = ERR_TLS_MEM; break;
            default:                 errCode = ERR_TLS; break;
        }
        return false;
    }

    String requete = "GET /marketplace/stop-monitoring?MonitoringRef=";
    requete += STOP_AREA_ROSA_PARKS;
    requete += " HTTP/1.0\r\nHost: ";
    requete += HOTE;
    requete += "\r\nAccept: application/json\r\napikey: ";
    requete += PRIM_TOKEN;
    requete += "\r\nConnection: close\r\n\r\n";
    if (tls.write((const uint8_t*)requete.c_str(), requete.length()) != requete.length()) {
        Log.println("[PRIM] envoi de la requête échoué");
        errCode = ERR_ENVOI;
        tls.fermer();
        return false;
    }

    // Ligne de statut : "HTTP/1.0 200 OK"
    tls.setTimeout(10000);
    String status = tls.readStringUntil('\n');
    status.trim();
    if (status.length() == 0) {
        Log.println("[PRIM] pas de réponse (timeout)");
        errCode = ERR_TIMEOUT;
        tls.fermer();
        return false;
    }
    int httpCode = 0;
    sscanf(status.c_str(), "HTTP/%*d.%*d %d", &httpCode);
    if (httpCode != 200) {
        Log.printf("[PRIM] HTTP %d : %s\n", httpCode, status.c_str());
        if (httpCode == 401 || httpCode == 403) errCode = ERR_TOKEN;
        else if (httpCode == 429)               errCode = ERR_RATE;
        else if (httpCode >= 500)               errCode = ERR_SERVEUR;
        else                                    errCode = ERR_HTTP;
        tls.fermer();
        return false;
    }

    // Saute les en-têtes (jusqu'à la ligne vide "\r\n\r\n"). Ils sont volumineux
    // (~3 Ko, dont un énorme content-security-policy) : on les lit sans les stocker.
    uint32_t etat = 0;  // derniers 4 octets lus
    int lus = 0;
    while (etat != 0x0D0A0D0A) {
        const int c = tls.read();
        if (c < 0 || ++lus > 16384) {
            Log.printf("[PRIM] fin des en-têtes introuvable (%d octets lus)\n", lus);
            errCode = ERR_VIDE;
            return false;
        }
        etat = (etat << 8) | (uint8_t)c;
    }
    return true;
}

bool timeSynced = false;
bool initialFetchDone = false;
uint32_t startMs = 0;
uint32_t lastPollMs = 0;

// PRIM limite à 1000 requêtes/jour (en-tête x-ratelimit-limit-day) : à 120 s on
// en fait ~720/jour. Après une erreur on réessaie plus vite, mais avec un recul
// progressif pour ne pas épuiser le quota (30 s, 60 s, 90 s, puis 120 s).
constexpr uint32_t POLL_INTERVAL_MS = 120000UL;
constexpr uint32_t RETRY_STEP_MS = 30000UL;
constexpr uint32_t MIN_REFETCH_MS = 20000UL;   // délai minimal entre deux requêtes
constexpr uint32_t NTP_GRACE_MS = 15000UL;     // délai avant d'afficher l'erreur NTP
uint8_t echecsConsecutifs = 0;

void refreshRerE() {
    if (!timeSynced) return;
    errCode = ERR_NONE;

    Tls13 tls;
    if (ouvrirReponseRosaParks(tls)) {
        readTrains(tls, TARGET_DESTINATION);
        tls.fermer();
    }
    initialFetchDone = true;

    if (errCode != ERR_NONE) {
        if (echecsConsecutifs < 255) echecsConsecutifs++;
        Log.printf("[PRIM] erreur E%02u (échec n°%u)\n", errCode, echecsConsecutifs);
    } else {
        echecsConsecutifs = 0;
        const time_t now = time(nullptr);
        Log.printf("[PRIM] %u trains à venir, prochain dans %ld s\n",
                   trainCount, trainCount ? (long)(trains[0].dep - now) : -1L);
    }
}

void begin() {
    timeSynced = false;
    initialFetchDone = false;
    trainCount = 0;
    lastOkMs = 0;
    errCode = ERR_NONE;
    startMs = millis();
    lastPollMs = 0;

    configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org");
}

// ---------------------------------------------------------------------------
//  Affichage
// ---------------------------------------------------------------------------

// Affiche un code d'erreur à 2 chiffres (dizaine en haut, unité en bas), violet clignotant
void drawError(uint8_t code, uint32_t frame) {
    if ((frame / 15) % 2 != 0) return;
    char tens[2] = {(char)('0' + (code / 10) % 10), 0};
    char units[2] = {(char)('0' + code % 10), 0};
    text::drawString(tens, 3, 0, COLOR_ERROR, CRGB::Black, fonts::BIG_DIGITS_3X5);
    text::drawString(units, 3, 5, COLOR_ERROR, CRGB::Black, fonts::BIG_DIGITS_3X5);
}

// Minutes en grand, centrées (1 ou 2 chiffres) sur les lignes 1 à 5
void drawMinutes(int minutes, const CRGB& color) {
    minutes = constrain(minutes, 0, 99);
    char buf[3];
    snprintf(buf, sizeof(buf), "%d", minutes);
    const int x = (minutes >= 10) ? 1 : 3;
    text::drawString(buf, x, DIGITS_ROW, color, CRGB::Black, fonts::BIG_DIGITS_3X5);
}

// Retard en minutes entières (0 à 9)
int delayMinutes(const Train& t) {
    if (t.aimed <= 0) return 0;
    const long d = ((long)(t.dep - t.aimed) + 30) / 60;
    return d < 0 ? 0 : (d > MATRIX_W ? MATRIX_W : (int)d);
}

// Couleur selon le statut du train : jaune si retardé, vert sinon.
// (Annulé et "trop tard" sont gérés à part : ils ne sont jamais le train principal.)
CRGB statusColor(const Train& t) {
    return delayMinutes(t) >= 1 ? COLOR_DELAYED : COLOR_ON_TIME;
}

// Radar : 1 pixel = RADAR_SECONDS_PER_PIXEL, gauche = maintenant, un pixel par train.
//   annulé  -> rouge clignotant        retardé -> jaune
//   trop tard pour l'atteindre -> gris        sinon -> vert (à l'heure)
// Le train principal est vif, les autres à ~40 % de luminosité.
void drawRadar(time_t now, int mainIdx) {
    for (int pass = 0; pass < 3; pass++) {   // 0 : annulés, 1 : autres, 2 : principal (par-dessus)
        for (uint8_t i = 0; i < trainCount; i++) {
            const Train& t = trains[i];
            const long secs = (long)(t.dep - now);
            if (secs < 0) continue;
            const int x = secs / RADAR_SECONDS_PER_PIXEL;
            if (x >= MATRIX_W) continue;

            const bool isMain = ((int)i == mainIdx);
            const int myPass = t.cancelled ? 0 : (isMain ? 2 : 1);
            if (myPass != pass) continue;

            CRGB c;
            if (t.cancelled) {
                if ((millis() / 400) % 2 != 0) continue;   // clignote
                c = COLOR_CANCELLED;
            } else if (secs < WALK_SECONDS) {
                c = COLOR_MISSED;
            } else {
                c = statusColor(t);
            }
            if (!isMain) c.nscale8(100);
            setPixel(x, RADAR_ROW, c);
        }
    }
}

// Sous le chiffre : retard du train principal (1 point jaune par minute, depuis la gauche)
void drawDelayRow(int mainIdx) {
    if (mainIdx < 0) return;
    const int lit = delayMinutes(trains[mainIdx]);
    for (int x = 0; x < lit; x++) setPixel(x, DELAY_ROW, COLOR_DELAYED);
}

void drawDashboard(time_t now, bool stale) {
    // Premier train non annulé qu'on peut encore attraper, et premier à venir tout court
    int mainIdx = -1, firstUpcoming = -1;
    for (uint8_t i = 0; i < trainCount; i++) {
        if (trains[i].cancelled) continue;
        const long secs = (long)(trains[i].dep - now);
        if (secs < 0) continue;
        if (firstUpcoming < 0) firstUpcoming = i;
        if (secs >= WALK_SECONDS) { mainIdx = i; break; }
    }

    if (mainIdx >= 0) {
        // Horaire temps réel (Expected, retard compris), arrondi vers le bas
        const long secs = (long)(trains[mainIdx].dep - now);
        CRGB color = statusColor(trains[mainIdx]);
        // La couleur dit le statut, la pulsation dit l'urgence
        if (PULSE_BELOW_SECONDS > 0 && secs < PULSE_BELOW_SECONDS) {
            color.nscale8(beatsin8(60, 150, 255));
        }
        drawMinutes((int)(secs / 60), color);
    } else if (firstUpcoming >= 0) {
        // Tous les trains connus sont déjà trop proches : gris
        drawMinutes((int)((long)(trains[firstUpcoming].dep - now) / 60), CRGB(60, 60, 60));
    } else {
        text::drawString("--", 1, 1, CRGB(120, 60, 0), CRGB::Black, fonts::FULL_3X5);
    }

    drawRadar(now, mainIdx);
    drawDelayRow(mainIdx);

    // Données anciennes : petit pixel gris qui clignote dans le coin
    if (stale && (millis() / 500) % 2 == 0) setPixel(MATRIX_W - 1, 0, CRGB(40, 40, 40));
}

// Atténue la matrice la nuit (sans toucher au réglage de luminosité de l'interface)
void applyNightDimming(time_t now) {
    struct tm t;
    localtime_r(&now, &t);
    if (t.tm_hour >= NIGHT_START_HOUR || t.tm_hour < NIGHT_END_HOUR) {
        nscale8(leds, NUM_LEDS, NIGHT_SCALE);
    }
}

void update(uint32_t frame) {
    FastLED.clear();

    const uint32_t nowMs = millis();
    struct tm timeinfo;

    if (!timeSynced) {
        if (getLocalTime(&timeinfo, 10)) {
            timeSynced = true;
        } else {
            // Attente de l'heure : tirets d'abord, puis code d'erreur si ça dure
            if (WiFi.status() != WL_CONNECTED) {
                drawError(ERR_WIFI, frame);
            } else if (nowMs - startMs > NTP_GRACE_MS) {
                drawError(ERR_NTP, frame);
            } else {
                text::drawString("--", 1, 2, CRGB::Orange, CRGB::Black, fonts::FULL_3X5);
            }
            FastLED.show();
            return;
        }
    }

    const time_t now = time(nullptr);

    // Premier fetch dès que l'heure est calée, puis toutes les 120 s. Après une
    // erreur : recul progressif. Dès que le premier train de la liste est parti,
    // on rafraîchit sans attendre (mais pas plus d'une requête toutes les 20 s).
    uint32_t intervalle = POLL_INTERVAL_MS;
    if (errCode != ERR_NONE && !isEmptyCode(errCode)) {
        intervalle = min(POLL_INTERVAL_MS, RETRY_STEP_MS * (uint32_t)max<uint8_t>(echecsConsecutifs, 1));
    } else if (trainCount > 0 && trains[0].dep <= now) {
        intervalle = MIN_REFETCH_MS;
    }
    if (!initialFetchDone || (nowMs - lastPollMs >= intervalle)) {
        lastPollMs = nowMs;
        refreshRerE();
    }

    const uint32_t age = lastOkMs ? (nowMs - lastOkMs) : 0xFFFFFFFFUL;
    const bool realError = errCode != ERR_NONE && !isEmptyCode(errCode);

    if (realError && age > STALE_MAX_MS) {
        // Pas de données récentes et la panne dure : on affiche le code d'erreur
        drawError(errCode, frame);
    } else {
        // Tableau de bord ; si l'erreur est récente, on garde les anciens
        // horaires (qui continuent de défiler) avec le pixel "périmé"
        drawDashboard(now, realError || (lastOkMs != 0 && age > STALE_WARN_MS));
    }

    applyNightDimming(now);
    FastLED.show();
}

}  // namespace

const Animation effects::rerE = {
    "rer-e",            // identifiant (sauvegarde des réglages)
    "RER E",            // nom affiché
    "🚆",               // icône
    AnimType::Effect,
    begin, update, nullptr};