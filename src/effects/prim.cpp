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
    ERR_TCP = 20, ERR_TLS = 21, ERR_TLS_MEM = 22, ERR_ENVOI = 23,
    ERR_TIMEOUT = 30, ERR_TOKEN = 31, ERR_RATE = 32, ERR_SERVEUR = 33, ERR_HTTP = 34, ERR_VIDE = 35,
    ERR_JSON = 40, ERR_AUCUN_PASSAGE = 41, ERR_AUCUNE_DEST = 42, ERR_HORAIRES = 43,
    ERR_STATUS = 44, ERR_JSON_MEM = 45,
};

uint8_t errCode = ERR_NONE;

// Heure (epoch) du prochain départ vers la destination. Renvoie 0 et positionne
// errCode si aucun départ exploitable.
time_t getNextRerEDeparture(const char* jsonPayload, const char* targetDestinationSubstring) {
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
        doc, jsonPayload, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(20));
    if (err == DeserializationError::NoMemory) {
        Serial.println("[PRIM] JSON : mémoire insuffisante");
        errCode = ERR_JSON_MEM;
        return 0;
    }
    if (err != DeserializationError::Ok) {
        Serial.printf("[PRIM] JSON illisible : %s (%u octets, fin : %s)\n", err.c_str(),
                      (unsigned)strlen(jsonPayload),
                      strlen(jsonPayload) > 40 ? jsonPayload + strlen(jsonPayload) - 40 : jsonPayload);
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

// Exécute la requête GET et renvoie le corps JSON (chaîne vide en cas d'erreur)
// PRIM n'accepte que le TLS 1.3 : on passe par notre client wolfSSL (Tls13)
// et une requête HTTP/1.0 écrite à la main (pas de réponse "chunked").
String fetchRosaParksJson() {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[PRIM] WiFi déconnecté");
        errCode = ERR_WIFI;
        return "";
    }

    // wolfSSL a besoin d'environ 40-50 Ko de tas pour la négociation
    const uint32_t libre = ESP.getFreeHeap();
    Serial.printf("[PRIM] tas libre : %u octets (plus grand bloc : %u)\n", libre, ESP.getMaxAllocHeap());
    if (ESP.getMaxAllocHeap() < 30000) {
        errCode = ERR_TLS_MEM;
        return "";
    }

    static const char* HOTE = "prim.iledefrance-mobilites.fr";
    Tls13 tls;
    if (!tls.ouvrir(HOTE)) {
        switch (tls.echec) {
            case Tls13::TCP:         errCode = ERR_TCP; break;
            case Tls13::MEMOIRE:     errCode = ERR_TLS_MEM; break;
            default:                 errCode = ERR_TLS; break;
        }
        return "";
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
        return "";
    }

    // Ligne de statut : "HTTP/1.0 200 OK"
    tls.setTimeout(10000);
    String status = tls.readStringUntil('\n');
    status.trim();
    if (status.length() == 0) {
        Serial.println("[PRIM] pas de réponse (timeout)");
        errCode = ERR_TIMEOUT;
        tls.fermer();
        return "";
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
        return "";
    }

    // Lit tout le reste (en-têtes + corps) jusqu'à la fermeture, puis coupe au
    // séparateur "\r\n\r\n". Plus robuste qu'une lecture ligne par ligne.
    String brut;
    brut.reserve(16384);
    uint32_t dernier = millis();
    while (millis() - dernier < 10000 && brut.length() < 150000) {
        const int c = tls.read();
        if (c < 0) break;
        brut += (char)c;
        dernier = millis();
    }
    tls.fermer();

    String payload;
    const int sep = brut.indexOf("\r\n\r\n");
    if (sep >= 0) {
        payload = brut.substring(sep + 4);
    } else {
        const int accolade = brut.indexOf('{');
        if (accolade >= 0) payload = brut.substring(accolade);
    }
    Serial.printf("[PRIM] reçu %u octets (corps %u) ; début : %.60s\n",
                  (unsigned)brut.length(), (unsigned)payload.length(), payload.c_str());
    if (payload.length() == 0) {
        Serial.println("[PRIM] corps de réponse vide");
        errCode = ERR_VIDE;
    }
    return payload;
}

bool timeSynced = false;
bool initialFetchDone = false;
uint32_t startMs = 0;
uint32_t lastPollMs = 0;
time_t nextDeparture = 0;

constexpr uint32_t POLL_INTERVAL_MS = 45000UL;
constexpr uint32_t RETRY_INTERVAL_MS = 10000UL;  // nouvel essai plus rapide après une erreur
constexpr uint32_t NTP_GRACE_MS = 15000UL;       // délai avant d'afficher l'erreur NTP

void refreshRerE() {
    if (!timeSynced) return;
    errCode = ERR_NONE;
    String payload = fetchRosaParksJson();
    if (errCode == ERR_NONE) {
        nextDeparture = getNextRerEDeparture(payload.c_str(), TARGET_DESTINATION);
    } else {
        nextDeparture = 0;
    }
    initialFetchDone = true;
    if (errCode != ERR_NONE) Serial.printf("[PRIM] erreur E%02u\n", errCode);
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

    // Premier fetch dès que l'heure est calée, puis toutes les 45 s (10 s après une erreur)
    const uint32_t intervalle = (errCode != ERR_NONE) ? RETRY_INTERVAL_MS : POLL_INTERVAL_MS;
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