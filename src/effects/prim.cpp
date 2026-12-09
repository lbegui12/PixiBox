#include "secrets.h"
#include "effects.h"
#include "../matrix.h"
#include "../text.h"

#include <ArduinoJson.h>
#include <time.h>

#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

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

int getNextRerEMinutes(const char* jsonPayload, const char* targetDestinationSubstring) {
    JsonDocument filter;
    JsonDocument doc;
    if (deserializeJson(doc, jsonPayload) != DeserializationError::Ok) {
        return -1;
    }

    time_t now = time(nullptr);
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
        }
    }

    if (bestDiffSec == LONG_MAX) return -1;
    return (int)(bestDiffSec / 60);
}

static const char* STOP_AREA_ROSA_PARKS = "STIF:StopArea:SP:58498:";
static const char* TARGET_DESTINATION = "Nanterre-La-Folie";

// Exécute la requête GET et renvoie le corps JSON (chaîne vide en cas d'erreur)
String fetchRosaParksJson() {
    if (WiFi.status() != WL_CONNECTED) {
        return "";
    }

    WiFiClientSecure client;
    // Pratique en prototypage pour éviter les erreurs de certificat ;
    // remplaçable par client.setCACert(...) en production
    client.setInsecure();

    HTTPClient http;
    http.setTimeout(8000);

    String url = "https://prim.iledefrance-mobilites.fr/marketplace/stop-monitoring?MonitoringRef=";
    url += STOP_AREA_ROSA_PARKS;

    if (!http.begin(client, url)) {
        return "";
    }

    http.addHeader("accept", "application/json");
    http.addHeader("apikey", PRIM_TOKEN);

    const int httpCode = http.GET();
    String payload;

    if (httpCode == HTTP_CODE_OK) {
        payload = http.getString();
    } else {
        Serial.printf("[PRIM] HTTP error: %d\n", httpCode);
    }
    http.end();

    return payload;
}

bool timeSynced = false;
bool initialFetchDone = false;
uint32_t lastSyncAttempt = 0;
uint32_t lastPollMs = 0;
int nextMinutes = -1;

constexpr uint32_t POLL_INTERVAL_MS = 45000UL;

void refreshRerE() {
    if (!timeSynced) return;
    String payload = fetchRosaParksJson();
    if (payload.length() > 0) {
        nextMinutes = getNextRerEMinutes(payload.c_str(), TARGET_DESTINATION);
        initialFetchDone = true;
    }
}

void begin() {
    timeSynced = false;
    initialFetchDone = false;
    nextMinutes = -1;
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

    if (nextMinutes < 0) {
        text::drawString("--", 1, 2, CRGB::Orange, CRGB::Black, fonts::FULL_3X5);
    } else {
        char buf[4];
        const int shownMin = (nextMinutes > 99) ? 99 : nextMinutes;
        snprintf(buf, sizeof(buf), "%02d", shownMin);

        // Couleur selon l'imminence du départ (rouge/orange <= 3 min, cyan/vert sinon)
        CRGB fg = CRGB::Aqua;
        if (shownMin <= 2) {
            fg = CRGB::Red;
        } else if (shownMin <= 5) {
            fg = CRGB::Orange;
        }

        text::drawString(buf, 1, 2, fg, CRGB::Black, fonts::BIG_DIGITS_3X5);

        // Petit point indicateur en bas à droite si le train est imminent (<= 1 min)
        if (shownMin <= 1 && ((frame / 15) % 2 == 0)) {
            leds[XY(8, 9)] = CRGB::Red;
        }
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