#include "secrets.h"
#include "effects.h"
#include "../matrix.h"
#include "../text.h"

#include <ArduinoJson.h>
#include <time.h>

#include <WiFi.h>
#include "../tls13.h"

namespace {

// Parse "2026-12-09T16:09:50.000Z" en timestamp epoch UTC
time_t parseIsoUtc(const char* iso) {
    if (!iso) return 0;
    struct tm tm{};
    int year, month, day, hour, minute, sec;
    if (sscanf(iso, "%d-%d-%dT%d:%d:%d", &year, &month, &day, &hour, &minute, &sec) != 6) {
        return 0;
    }
    tm.tm_year = year - 1900;
    tm.tm_mon  = month - 1;
    tm.tm_mday = day;
    tm.tm_hour = hour;
    tm.tm_min  = minute;
    tm.tm_sec  = sec;
    tm.tm_isdst = 0;

    char* oldTz = getenv("TZ");
    String savedTz = oldTz ? String(oldTz) : "";
    setenv("TZ", "UTC0", 1);
    tzset();
    time_t t = mktime(&tm);
    if (savedTz.length() > 0) {
        setenv("TZ", savedTz.c_str(), 1);
    } else {
        unsetenv("TZ");
    }
    tzset();
    return t;
}

// ---------------------------------------------------------------------------
// Codes d'erreur affichés à l'écran (2 chiffres : dizaine en haut, unité en bas,
// rouge clignotant). 0 = pas d'erreur.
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

// Heure (epoch) du prochain départ vers la destination. Renvoie 0 et positionne
// errCode si aucun départ exploitable.
// Le JSON est lu en flux directement depuis la connexion TLS (la réponse peut
// dépasser 80 Ko en journée : impossible à stocker dans un String).
time_t getNextRerEDeparture(Stream& in, const char* targetDestinationSubstring) {
    // La réponse SIRI est imbriquée sur 11 niveaux : la limite par défaut
    // d'ArduinoJson (10) la rejette avec "TooDeep". On la relève, et on filtre
    // pour ne garder que les champs utiles (économie de mémoire).
    JsonDocument filter;
    JsonObject f = filter["Siri"]["ServiceDelivery"]["StopMonitoringDelivery"][0].to<JsonObject>();
    f["Status"] = true;
    JsonObject fv = f["MonitoredStopVisit"][0].to<JsonObject>()["MonitoredVehicleJourney"].to<JsonObject>();
    fv["DestinationName"][0]["value"] = true;
    fv["MonitoredCall"]["ExpectedDepartureTime"] = true;
    fv["MonitoredCall"]["AimedDepartureTime"] = true;

    JsonDocument doc;
    const DeserializationError err = deserializeJson(
        doc, in, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(20));
    if (err == DeserializationError::NoMemory) {
        Serial.println("[PRIM] JSON : mémoire insuffisante");
        errCode = ERR_JSON_MEM;
        return 0;
    }
    if (err == DeserializationError::EmptyInput) {
        Serial.println("[PRIM] corps de réponse vide");
        errCode = ERR_VIDE;
        return 0;
    }
    if (err != DeserializationError::Ok) {
        Serial.printf("[PRIM] JSON illisible : %s\n", err.c_str());
        errCode = ERR_JSON;
        return 0;
    }

    JsonObject delivery = doc["Siri"]["ServiceDelivery"]["StopMonitoringDelivery"][0];
    const char* status = delivery["Status"] | "true";
    if (strcmp(status, "false") == 0) {
        Serial.println("[PRIM] Status=false dans la réponse");
        errCode = ERR_STATUS;
        return 0;
    }

    JsonArray visits = delivery["MonitoredStopVisit"];
    if (visits.isNull() || visits.size() == 0) {
        Serial.println("[PRIM] aucun passage annoncé");
        errCode = ERR_AUCUN_PASSAGE;
        return 0;
    }

    time_t now = time(nullptr);
    time_t bestDep = 0;
    long bestDiffSec = LONG_MAX;
    int matching = 0;

    for (JsonObject visit : visits) {
        JsonObject mvj = visit["MonitoredVehicleJourney"];
        const char* dest = mvj["DestinationName"][0]["value"] | "";
        if (targetDestinationSubstring && targetDestinationSubstring[0] != '\0') {
            if (strstr(dest, targetDestinationSubstring) == nullptr) continue;
        }
        matching++;

        // Horaire prévu en temps réel, à défaut l'horaire théorique
        JsonObject call = mvj["MonitoredCall"];
        const char* dep = call["ExpectedDepartureTime"] | (const char*)(call["AimedDepartureTime"] | "");
        time_t depTime = parseIsoUtc(dep);
        if (depTime <= 0) continue;

        long diff = (long)difftime(depTime, now);
        if (diff >= 0 && diff < bestDiffSec) {
            bestDiffSec = diff;
            bestDep = depTime;
        }
    }

    if (matching == 0) {
        Serial.printf("[PRIM] %d passages, aucun vers \"%s\"\n", (int)visits.size(), targetDestinationSubstring);
        errCode = ERR_AUCUNE_DEST;
    } else if (bestDep == 0) {
        Serial.printf("[PRIM] %d trains vers la destination mais horaires absents/passés\n", matching);
        errCode = ERR_HORAIRES;
    } else {
        errCode = ERR_NONE;
    }
    return bestDep;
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
        Serial.println("[PRIM] WiFi déconnecté");
        errCode = ERR_WIFI;
        return false;
    }

    // wolfSSL a besoin d'environ 40-50 Ko de tas pour la négociation
    const uint32_t libre = ESP.getFreeHeap();
    Serial.printf("[PRIM] tas libre : %u octets (plus grand bloc : %u)\n", libre, ESP.getMaxAllocHeap());
    if (ESP.getMaxAllocHeap() < 30000) {
        errCode = ERR_TLS_MEM;
        return false;
    }

    static const char* HOTE = "prim.iledefrance-mobilites.fr";
    if (!tls.ouvrir(HOTE)) {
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
        Serial.println("[PRIM] envoi de la requête échoué");
        errCode = ERR_ENVOI;
        tls.fermer();
        return false;
    }

    // Ligne de statut : "HTTP/1.0 200 OK"
    tls.setTimeout(10000);
    String status = tls.readStringUntil('\n');
    status.trim();
    if (status.length() == 0) {
        Serial.println("[PRIM] pas de réponse (timeout)");
        errCode = ERR_TIMEOUT;
        tls.fermer();
        return false;
    }
    int httpCode = 0;
    sscanf(status.c_str(), "HTTP/%*d.%*d %d", &httpCode);
    if (httpCode != 200) {
        Serial.printf("[PRIM] HTTP %d : %s\n", httpCode, status.c_str());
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
            Serial.printf("[PRIM] fin des en-têtes introuvable (%d octets lus)\n", lus);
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
time_t nextDeparture = 0;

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
    nextDeparture = 0;

    Tls13 tls;
    if (ouvrirReponseRosaParks(tls)) {
        nextDeparture = getNextRerEDeparture(tls, TARGET_DESTINATION);
        tls.fermer();
    }
    initialFetchDone = true;

    if (errCode != ERR_NONE) {
        if (echecsConsecutifs < 255) echecsConsecutifs++;
        Serial.printf("[PRIM] erreur E%02u (échec n°%u)\n", errCode, echecsConsecutifs);
    } else {
        echecsConsecutifs = 0;
        struct tm dep;
        localtime_r(&nextDeparture, &dep);
        Serial.printf("[PRIM] prochain départ : %02d:%02d\n", dep.tm_hour, dep.tm_min);
    }
}

void begin() {
    timeSynced = false;
    initialFetchDone = false;
    nextDeparture = 0;
    errCode = ERR_NONE;
    startMs = millis();
    lastPollMs = 0;

    configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org");
}

// Affiche un code d'erreur à 2 chiffres (dizaine en haut, unité en bas), rouge clignotant
void drawError(uint8_t code, uint32_t frame) {
    if ((frame / 15) % 2 != 0) return;  // clignotement : l'heure, elle, ne clignote jamais
    char tens[2] = {(char)('0' + (code / 10) % 10), 0};
    char units[2] = {(char)('0' + code % 10), 0};
    text::drawString(tens, 3, 0, CRGB::Red, CRGB::Black, fonts::BIG_DIGITS_3X5);
    text::drawString(units, 3, 5, CRGB::Red, CRGB::Black, fonts::BIG_DIGITS_3X5);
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

    // Premier fetch dès que l'heure est calée, puis toutes les 120 s. Après une
    // erreur : recul progressif. Dès que le train affiché est parti, on rafraîchit
    // sans attendre (mais pas plus d'une requête toutes les 20 s).
    uint32_t intervalle = POLL_INTERVAL_MS;
    if (errCode != ERR_NONE) {
        intervalle = min(POLL_INTERVAL_MS, RETRY_STEP_MS * (uint32_t)max<uint8_t>(echecsConsecutifs, 1));
    } else if (nextDeparture > 0 && time(nullptr) >= nextDeparture) {
        intervalle = MIN_REFETCH_MS;
    }
    if (!initialFetchDone || (nowMs - lastPollMs >= intervalle)) {
        lastPollMs = nowMs;
        refreshRerE();
    }

    if (errCode != ERR_NONE) {
        drawError(errCode, frame);
    } else if (nextDeparture <= 0) {
        text::drawString("--", 1, 2, CRGB::Orange, CRGB::Black, fonts::FULL_3X5);
    } else {
        // Heure locale du prochain départ, affichée sur 2 lignes : HH puis MM
        struct tm dep;
        localtime_r(&nextDeparture, &dep);
        char hh[4], mm[4];
        snprintf(hh, sizeof(hh), "%02d", dep.tm_hour);
        snprintf(mm, sizeof(mm), "%02d", dep.tm_min);

        // Couleur selon l'imminence du départ (rouge <= 2 min, orange <= 5 min)
        const long diffMin = (long)difftime(nextDeparture, time(nullptr)) / 60;
        CRGB fg = CRGB::Aqua;
        if (diffMin <= 2) {
            fg = CRGB::Red;
        } else if (diffMin <= 5) {
            fg = CRGB::Orange;
        }

        text::drawString(hh, 1, 0, fg, CRGB::Black, fonts::BIG_DIGITS_3X5);
        text::drawString(mm, 1, 5, fg, CRGB::Black, fonts::BIG_DIGITS_3X5);
    }

    FastLED.show();
}



}



const Animation effects::rerE = {
    "rer-e",            // identifiant (sauvegarde des réglages)
    "RER E",            // nom affiché
    "🚆",               // icône
    AnimType::Effect,
    begin, update, nullptr};