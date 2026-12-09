#include <stdio.h>
#include <time.h>

// src/effects/clock.cpp
#include "effects.h"
#include "../matrix.h"
#include "../text.h"


namespace {
struct Point {
    int x;
    int y;
};

// 34 cases du périmètre extérieur sur une matrice 9x10 (sens horaire)
constexpr size_t PERIMETER_COUNT = 34;
constexpr Point PERIMETER[PERIMETER_COUNT] = {
    // Haut : x = 0..8, y = 0
    {4, 0}, {5, 0}, {6, 0}, {7, 0}, {8, 0},
    // Droite : x = 8, y = 1..8
    {8, 1}, {8, 2}, {8, 3}, {8, 4}, {8, 5}, {8, 6}, {8, 7}, {8, 8},
    // Bas : x = 8..0, y = 9
    {8, 9}, {7, 9}, {6, 9}, {5, 9}, {4, 9}, {3, 9}, {2, 9}, {1, 9}, {0, 9},
    // Gauche : x = 0, y = 8..1
    {0, 8}, {0, 7}, {0, 6}, {0, 5}, {0, 4}, {0, 3}, {0, 2}, {0, 1}, {0, 0}, {1, 0}, {2, 0}, {3, 0}, 
};

void drawSecondSpinner(const struct tm& timeinfo) {
    static int lastSec = -1;
    static uint32_t secStartMs = 0;

    const uint32_t now = millis();
    if (timeinfo.tm_sec != lastSec) {
        lastSec = timeinfo.tm_sec;
        secStartMs = now;
    }

    const float subSec = constrain((now - secStartMs) / 1000.0f, 0.0f, 0.999f);
    const float exactSec = (float)timeinfo.tm_sec + subSec;
    const float pos = (exactSec * (float)PERIMETER_COUNT) / 60.0f;
    const size_t head = ((size_t)pos) % PERIMETER_COUNT;

    for (size_t i = 0; i <= head; i++) {
        const Point p = PERIMETER[i];
        leds[XY(p.x, p.y)] = CRGB::Gold;
    }
    
}

constexpr const char* TZ_INFO = "CET-1CEST,M3.5.0,M10.5.0/3";
constexpr const char* NTP_SERVER_1 = "pool.ntp.org";
constexpr const char* NTP_SERVER_2 = "time.google.com";

bool timeSynced = false;
uint32_t lastSyncAttempt = 0;

bool syncTime(uint32_t timeoutMs = 3000) {
    configTzTime(TZ_INFO, NTP_SERVER_1, NTP_SERVER_2);
    
    struct tm timeinfo;
    const uint32_t start = millis();
    while (!getLocalTime(&timeinfo, 100)) {
        if (millis() - start >= timeoutMs) {
            return false;
        }
    }
    timeSynced = true;
    return true;
}

void begin() {
    timeSynced = false;
    lastSyncAttempt = millis();
    syncTime(3000);
}

void update(uint32_t frame) {
    FastLED.clear();
    
    if (!timeSynced && (millis() - lastSyncAttempt > 10000)) {
        lastSyncAttempt = millis();
        syncTime(1000);
    }

    struct tm timeinfo;
    if (!getLocalTime(&timeinfo, 10)) {
        text::drawString("--", 1, 2, CRGB::Orange, CRGB::Black, fonts::FULL_3X5);
        FastLED.show();
        return;
    }

    drawSecondSpinner(timeinfo);

    char buf[4];    
    snprintf(buf, sizeof(buf), "%02d", timeinfo.tm_hour);
    text::drawString(buf, 1, 0, CRGB::WhiteSmoke, CRGB::Black, fonts::BIG_DIGITS_3X5);

    snprintf(buf, sizeof(buf), "%02d", timeinfo.tm_min);
    text::drawString(buf, 1, 5, CRGB::Aqua, CRGB::Black, fonts::BIG_DIGITS_3X5);
    

    FastLED.show();
}

}  // namespace

const Animation effects::clock = {
    "clock",            // identifiant (sauvegarde des réglages)
    "Horloge",          // nom affiché
    "🕑",               // icône
    AnimType::Effect,
    begin, update, nullptr
};