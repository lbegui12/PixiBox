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

// Renvoie l'heure (epoch) du prochain départ vers la destination, 0 si aucun
time_t getNextRerEDeparture(const char* jsonPayload, const char* targetDestinationSubstring) {
    JsonDocument doc;
    if (deserializeJson(doc, jsonPayload) != DeserializationError::Ok) {
        return 0;
    }

    time_t now = time(nullptr);
    time_t bestDep = 0;
    long bestDiffSec = LONG_MAX;

    JsonArray visits = doc["Siri"]["ServiceDelivery"]["StopMonitoringDelivery"][0]["MonitoredStopVisit"];
    for (JsonObject visit : visits) {
        JsonObject mvj = visit["MonitoredVehicleJourney"];
        const char* dest = mvj["DestinationName"][0]["value"] | "";
        if (targetDestinationSubstring && targetDestinationSubstring[0] != '\0') {
            if (strstr(dest, targetDestinationSubstring) == nullptr) continue;
        }

        const char* expDep = mvj["MonitoredCall"]["ExpectedDepartureTime"] | "";
        time_t depTime = parseIsoUtc(expDep);
        if (depTime <= 0) continue;

        long diff = (long)difftime(depTime, now);
        if (diff >= 0 && diff < bestDiffSec) {
            bestDiffSec = diff;
            bestDep = depTime;
        }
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
        return "";
    }

    static const char* HOTE = "prim.iledefrance-mobilites.fr";
    Tls13 tls;
    if (!tls.ouvrir(HOTE)) {
        return "";
    }

    tls.print("GET /marketplace/stop-monitoring?MonitoringRef=");
    tls.print(STOP_AREA_ROSA_PARKS);
    tls.print(" HTTP/1.0\r\nHost: ");
    tls.print(HOTE);
    tls.print("\r\nAccept: application/json\r\napikey: ");
    tls.print(PRIM_TOKEN);
    tls.print("\r\nConnection: close\r\n\r\n");

    // Ligne de statut : "HTTP/1.0 200 OK"
    tls.setTimeout(10000);
    String status = tls.readStringUntil('\n');
    if (status.indexOf(" 200") < 0) {
        Serial.printf("[PRIM] HTTP error: %s\n", status.c_str());
        tls.fermer();
        return "";
    }

    // Saute les en-têtes (ligne vide), puis lit le corps jusqu'à la fermeture
    while (true) {
        String ligne = tls.readStringUntil('\n');
        if (ligne.length() == 0 || ligne == "\r") break;
    }

    String payload;
    payload.reserve(16384);
    uint32_t dernier = millis();
    while (millis() - dernier < 10000) {
        const int c = tls.read();
        if (c < 0) break;
        payload += (char)c;
        dernier = millis();
    }
    tls.fermer();
    return payload;
}

bool timeSynced = false;
bool initialFetchDone = false;
uint32_t lastSyncAttempt = 0;
uint32_t lastPollMs = 0;
time_t nextDeparture = 0;

constexpr uint32_t POLL_INTERVAL_MS = 45000UL;

void refreshRerE() {
    if (!timeSynced) return;
    String payload = fetchRosaParksJson();
    if (payload.length() > 0) {
        nextDeparture = getNextRerEDeparture(payload.c_str(), TARGET_DESTINATION);
        initialFetchDone = true;
    }
}

void begin() {
    timeSynced = false;
    initialFetchDone = false;
    nextDeparture = 0;
    lastSyncAttempt = millis();
    lastPollMs = 0;

    configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org");
}

void update(uint32_t frame) {
    FastLED.clear();

    const uint32_t nowMs = millis();
    struct tm timeinfo;

    if (!timeSynced) {
        if (getLocalTime(&timeinfo, 10)) {
            timeSynced = true;
        } else {
            if (nowMs - lastSyncAttempt > 10000UL) {
                lastSyncAttempt = nowMs;
            }
            text::drawString("--", 1, 2, CRGB::Orange, CRGB::Black, fonts::FULL_3X5);
            FastLED.show();
            return;
        }
    }

    // Premier fetch dès que l'heure est calée, puis toutes les 45s
    if (!initialFetchDone || (nowMs - lastPollMs >= POLL_INTERVAL_MS)) {
        lastPollMs = nowMs;
        refreshRerE();
    }

    if (nextDeparture <= 0) {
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