#pragma once
#include <Arduino.h>
#include <FastLED.h>

struct Glyph3x5 {
    char ch;
    uint8_t cols[3];
    uint8_t advanceX; 
};

struct Font3x5 {
    const Glyph3x5* glyphs;
    size_t count;
    uint8_t width = 3; 
    uint8_t height = 5;
    uint8_t advanceX = 4; // 3px de glyphe + 1px d'espacement par défaut
};

namespace fonts {
    extern const Font3x5 FULL_3X5;
    extern const Font3x5 BIG_DIGITS_3X5;
}

namespace text {
    
    // Police globale active (modifiable n'importe où si besoin)
    extern const Font3x5* currentFont;

    void setFont(const Font3x5& font);
    const Font3x5& getFont();

    void drawChar(char c, int x, int y, CRGB fontColor, CRGB backColor, const Font3x5& font);
    inline void drawChar(char c, int x, int y, CRGB fontColor, CRGB backColor) {
        drawChar(c, x, y, fontColor, backColor, getFont());
    }

    void drawString(const char* str, int x, int y, CRGB fontColor, CRGB backColor, const Font3x5& font);
    inline void drawString(const char* str, int x, int y, CRGB fontColor, CRGB backColor) {
        drawString(str, x, y, fontColor, backColor, getFont());
    }
    void drawCenterString(const char* str, CRGB fontColor, CRGB backColor, const Font3x5& font);
    inline void drawCenterString(const char* str, CRGB fontColor, CRGB backColor) {
        drawCenterString(str, fontColor, backColor, getFont());
    }

    void drawScrollingText(const char* str, int y, CRGB fontColor, CRGB backColor, uint32_t frame, const Font3x5& font);
    inline void drawScrollingText(const char* str, int y, CRGB fontColor, CRGB backColor, uint32_t frame) {
        drawScrollingText(str, y, fontColor, backColor, frame, getFont());
    }
}