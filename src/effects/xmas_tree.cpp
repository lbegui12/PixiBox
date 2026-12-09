#include "effects.h"
#include "../matrix.h"

namespace {
struct Point {
int x;
int y;
};

struct Snowflake {
int x;
float y;
float speed;
};

// 29 points pour le feuillage du sapin sur une matrice 9x10
constexpr size_t TREE_COUNT = 27;
constexpr Point TREE[TREE_COUNT] = {
    {3, 1}, {4, 1}, {5, 1},
    // Étage 2 (milieu)
    {4, 2},
    {3, 3}, {4, 3}, {5, 3},
    {2, 4}, {3, 4}, {4, 4}, {5, 4}, {6, 4},
    // Étage 3 (bas)
    {3, 5}, {4, 5}, {5, 5},
    {2, 6}, {3, 6}, {4, 6}, {5, 6}, {6, 6},
    {1, 7}, {2, 7}, {3, 7}, {4, 7}, {5, 7}, {6, 7}, {7, 7},
};
constexpr CRGB TREE_COLOR = CRGB::DarkGreen;

constexpr size_t TRUNK_COUNT = 2;
constexpr Point TRUNK[TRUNK_COUNT] = {
    {4, 8}, {4, 9},
};
constexpr CRGB TRUNK_COLOR = CRGB(102, 51, 0);  

constexpr size_t FLOOR_COUNT = 8;
constexpr Point FLOOR[FLOOR_COUNT] = {
    {0, 9}, {1, 9}, {2, 9}, {3, 9},  {5, 9}, {6, 9}, {7, 9}, {8, 9},
};

constexpr size_t STAR_COUNT = 1;
constexpr Point STAR[STAR_COUNT] = {
    {4, 0},
};

constexpr size_t LIGHT_COUNT = 12;

struct Ornament {
  size_t treeIdx;
  uint8_t hue;
  uint8_t phase;
  uint8_t speed;
};

struct FixedOrnament {
    int x;
    int y;
    uint8_t hue;
    uint8_t phase;
    uint8_t speed;
};

constexpr size_t FIXED_LIGHT_COUNT = 8;
FixedOrnament fixedLights[FIXED_LIGHT_COUNT] = {
    {4, 2, 0,   0,   5},   // Rouge
    {2, 4, 42,  64,  6},   // Or
    {5, 4, 128, 128, 4},   // Cyan
    {3, 5, 200, 192, 7},   // Rose
    {5, 5, 0,   32,  5},   // Rouge
    {2, 7, 42,  160, 6},   // Or
    {6, 7, 160, 96,  5},   // Bleu
    {4, 6, 250, 0,   4},   
};


constexpr size_t SNOW_COUNT = 7;
Snowflake snow[SNOW_COUNT];

bool isTreePixel(int x, int y) {
    if(x > 3 && x < 5) return true; 
    for (size_t i = 0; i < STAR_COUNT; i++) {
        if (STAR[i].x == x && STAR[i].y == y) return true;
    }
    for (size_t i = 0; i < FLOOR_COUNT; i++) {
        if (FLOOR[i].x == x && FLOOR[i].y == y) return true;
    }
    for (size_t i = 0; i < TRUNK_COUNT; i++) {
        if (TRUNK[i].x == x && TRUNK[i].y == y) return true;
    }
    for (size_t i = 0; i < TREE_COUNT; i++) {
        if (TREE[i].x == x && TREE[i].y == y) return true;
    }
    return false;
}

void respawnFlake(Snowflake& f, bool randomY) {
    f.x = (int)random(0, MATRIX_W);
    f.y = randomY ? (float)random(0, MATRIX_H) : 0.0f;
    f.speed = 0.08f + (random(0, 12) * 0.01f);
}

inline void setPixelSafe(int x, int y, const CRGB& c) {
  if (x < 0 || x >= MATRIX_W || y < 0 || y >= MATRIX_H) return;
  leds[XY(x, y)] = c;
}

void begin() {
    for (size_t i = 0; i < SNOW_COUNT; i++) {
        respawnFlake(snow[i], true);
    }
}

void update(uint32_t frame) {
    fill_solid(leds, NUM_LEDS, CRGB::MidnightBlue); 

    // 1. Neige en arrière-plan (uniquement hors sapin / tronc / étoile)
    for (size_t i = 0; i < SNOW_COUNT; i++) {
        snow[i].y += snow[i].speed;
        if (snow[i].y >= MATRIX_H) {
            respawnFlake(snow[i], false);
        }
        const int sx = snow[i].x;
        const int sy = (int)snow[i].y;
        if (sx >= 0 && sx < MATRIX_W && sy >= 0 && sy < MATRIX_H && !isTreePixel(sx, sy)) {
            setPixelSafe(sx, sy, CRGB(150, 180, 220));
        }
    }

    // 2. Feuillage et tronc
    for (size_t i = 0; i < TREE_COUNT; i++) {
        const Point p = TREE[i];
        setPixelSafe(p.x, p.y, TREE_COLOR);
    }
    for (size_t i = 0; i < TRUNK_COUNT; i++) {
        const Point p = TRUNK[i];
        setPixelSafe(p.x, p.y, TRUNK_COLOR);
    }
    for (size_t i = 0; i < FLOOR_COUNT; i++) {
        const Point p = FLOOR[i];
        setPixelSafe(p.x, p.y, CRGB(150, 180, 220));
    }

    // 3. Boules de Noël scintillantes
    for (size_t i = 0; i < FIXED_LIGHT_COUNT; i++) {
        fixedLights[i].phase += fixedLights[i].speed;


        // Onde 0..255 -> luminosité entre 35 et 255 pour un vrai scintillement
        const uint8_t wave = sin8(fixedLights[i].phase);
        const Point p = {fixedLights[i].x, fixedLights[i].y};
        
        const CRGB ornamentColor = CHSV(fixedLights[i].hue, 255, 255);
        CRGB color = blend(TREE_COLOR, ornamentColor, wave);

        setPixelSafe(p.x, p.y, color);
    }

    // 4. Étoile scintillante au sommet
    const uint8_t starBrightness = beatsin8(45, 130, 255);
    for (size_t i = 0; i < STAR_COUNT; i++) {
        const Point p = STAR[i];
        setPixelSafe(p.x, p.y, CHSV(60, 255, starBrightness));
    }

    FastLED.show();
}

}  // namespace

const Animation effects::xmasTree = {
    "xmas-tree",        // identifiant (sauvegarde des réglages)
    "Arbre de Noël",    // nom affiché
    "🎄",               // icône
    AnimType::Effect,
    begin, update, nullptr};