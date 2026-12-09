#include <cstring>

#include "text.h"
#include "matrix.h"



namespace fonts {
    constexpr Glyph3x5 FULL_GLYPHS[] = {
        // --- Majuscules A-M ---
        { 'A' , { 0x0F, 0x14, 0x0F }, 4 }, // 'A' : 0b01111, 0b10100, 0b01111
        { 'B' , { 0x1F, 0x15, 0x0A }, 4 }, // 'B' : 0b11111, 0b10101, 0b01010
        { 'C' , { 0x0E, 0x11, 0x11 }, 4 }, // 'C' : 0b01110, 0b10001, 0b10001
        { 'D' , { 0x1F, 0x11, 0x0E }, 4 }, // 'D' : 0b11111, 0b10001, 0b01110
        { 'E' , { 0x1F, 0x15, 0x11 }, 4 }, // 'E' : 0b11111, 0b10101, 0b10001
        { 'F' , { 0x1F, 0x14, 0x10 }, 4 }, // 'F' : 0b11111, 0b10100, 0b10000
        { 'G' , { 0x0E, 0x11, 0x17 }, 4 }, // 'G'  : 0b01110, 0b10001, 0b10111
        { 'H' , { 0x1F, 0x04, 0x1F }, 4 }, // 'H' : 0b11111, 0b00100, 0b11111
        { 'I' , { 0x11, 0x1F, 0x11 }, 4 }, // 'I' : 0b10001, 0b11111, 0b10001
        { 'J' , { 0x02, 0x01, 0x1E }, 4 }, // 'J' : 0b00010, 0b00001, 0b11110
        { 'K' , { 0x1F, 0x04, 0x1B }, 4 }, // 'K' : 0b11111, 0b00100, 0b11011
        { 'L' , { 0x1F, 0x01, 0x01 }, 4 }, // 'L' : 0b11111, 0b00001, 0b00001
        { 'M' , { 0x1F, 0x08, 0x1F }, 4 }, // 'M' : 0b11111, 0b01000, 0b11111
        // --- Majuscules N-Z ---
        { 'N' , { 0x1F, 0x0E, 0x1F }, 4 }, // 'N'  : 0b11111, 0b01110, 0b11111
        { 'O' , { 0x0E, 0x11, 0x0E }, 4 }, // 'O'  : 0b01110, 0b10001, 0b01110
        { 'P' , { 0x1F, 0x14, 0x08 }, 4 }, // 'P'  : 0b11111, 0b10100, 0b01000
        { 'Q' , { 0x0E, 0x13, 0x1D }, 4 }, // 'Q'  : 0b01110, 0b10011, 0b11101
        { 'R' , { 0x1F, 0x14, 0x0B }, 4 }, // 'R'  : 0b11111, 0b10100, 0b01011
        { 'S' , { 0x0D, 0x15, 0x16 }, 4 }, // 'S'  : 0b01101, 0b10101, 0b10110
        { 'T' , { 0x10, 0x1F, 0x10 }, 4 }, // 'T' : 0b10000, 0b11111, 0b10000
        { 'U' , { 0x1F, 0x01, 0x1F }, 4 }, // 'U' : 0b11111, 0b00001, 0b11111
        { 'V' , { 0x1E, 0x01, 0x1E }, 4 }, // 'V' : 0b11110, 0b00001, 0b11110
        { 'W' , { 0x1F, 0x02, 0x1F }, 4 }, // 'W' : 0b11111, 0b00010, 0b11111
        { 'X' , { 0x1B, 0x04, 0x1B }, 4 }, // 'X' : 0b11011, 0b00100, 0b11011
        { 'Y' , { 0x18, 0x07, 0x18 }, 4 }, // 'Y' : 0b11000, 0b00111, 0b11000
        { 'Z' , { 0x13, 0x15, 0x19 }, 4 }, // 'Z' : 0b10011, 0b10101, 0b11001
        
        // --- Minuscules a-m ---
        { 'a' , { 0x06, 0x09, 0x0F }, 4 }, // 'a'  : 0b00110, 0b01001, 0b01111
        { 'b' , { 0x1F, 0x09, 0x06 }, 4 }, // 'b'  : 0b11111, 0b01001, 0b00110
        { 'c' , { 0x06, 0x09, 0x09 }, 4 }, // 'c'  : 0b00110, 0b01001, 0b01001
        { 'd' , { 0x06, 0x09, 0x1F }, 4 }, // 'd'  : 0b00110, 0b01001, 0b11111
        { 'e' , { 0x06, 0x0B, 0x05 }, 4 }, // 'e'  : 0b00110, 0b01011, 0b00101
        { 'f' , { 0x04, 0x0F, 0x14 }, 4 }, // 'f'  : 0b00100, 0b01111, 0b10100
        { 'g' , { 0x05, 0x0D, 0x0E }, 4 }, // 'g'  : 0b00101, 0b01101, 0b01110
        { 'h' , { 0x1F, 0x04, 0x03 }, 4 }, // 'h' : 0b11111, 0b00100, 0b00011
        { 'i' , { 0x17, 0x00, 0x00 }, 2 }, // 'i' : 0b00000, 0b10111, 0b00000
        { 'j' , { 0x01, 0x16, 0x00 }, 3 }, // 'j'  : 0b00001, 0b10110, 0b00000
        { 'k' , { 0x1F, 0x04, 0x0B }, 4 }, // 'k'  : 0b11111, 0b00100, 0b01011
        { 'l' , { 0x1E, 0x01, 0x00 }, 3 }, // 'l'  : 0b00000, 0b11110, 0b00001
        { 'm' , { 0x0F, 0x04, 0x0F }, 4 }, // 'm'  : 0b01111, 0b00100, 0b01111
        
        // --- Minuscules n-z ---
        { 'n' , { 0x0F, 0x08, 0x07 }, 4 }, // 'n' : 0b01111, 0b01000, 0b00111
        { 'o' , { 0x07, 0x05, 0x07 }, 4 }, // 'o' : 0b00111, 0b00101, 0b00111
        { 'p' , { 0x0F, 0x0A, 0x04 }, 4 }, // 'p' : 0b01111, 0b01010, 0b00100
        { 'q' , { 0x04, 0x0A, 0x0F }, 4 }, // 'q' : 0b00100, 0b01010, 0b01111
        { 'r' , { 0x07, 0x08, 0x04 }, 4 }, // 'r'  : 0b00111, 0b01000, 0b00100
        { 's' , { 0x05, 0x09, 0x0A }, 4 }, // 's'  : 0b00101, 0b01001, 0b01010
        { 't' , { 0x08, 0x1E, 0x09 }, 4 }, // 't'  : 0b01000, 0b11110, 0b01001
        { 'u' , { 0x0E, 0x01, 0x0F }, 4 }, // 'u'  : 0b01110, 0b00001, 0b01111
        { 'v' , { 0x0E, 0x01, 0x0E }, 4 }, // 'v'  : 0b01110, 0b00001, 0b01110
        { 'w' , { 0x0F, 0x02, 0x0F }, 4 }, // 'w'  : 0b01111, 0b00010, 0b01111
        { 'x' , { 0x09, 0x06, 0x09 }, 4 }, // 'x'  : 0b01001, 0b00110, 0b01001
        { 'y' , { 0x08, 0x05, 0x0E }, 4 }, // 'y'  : 0b01000, 0b00101, 0b01110
        { 'z' , { 0x0B, 0x09, 0x0D }, 4 }, // 'z'  : 0b01011, 0b01001, 0b01101
        
        // --- Chiffres et symboles (ligne 5) ---
        { '`',  { 0x10, 0x08, 0x00 }, 3 }, // '`'  : 0b10000, 0b01000, 0b00000
        { '1' , { 0x09, 0x1F, 0x01 }, 4 }, // '1'  : 0b01001, 0b11111, 0b00001
        { '2' , { 0x13, 0x15, 0x09 }, 4 }, // '2'  : 0b10011, 0b10101, 0b01001
        { '3' , { 0x11, 0x15, 0x0A }, 4 }, // '3'  : 0b10001, 0b10101, 0b01010
        { '4' , { 0x06, 0x0A, 0x1F }, 4 }, // '4'  : 0b00110, 0b01010, 0b11111
        { '5' , { 0x1D, 0x15, 0x12 }, 4 }, // '5'  : 0b11101, 0b10101, 0b10010
        { '6' , { 0x1F, 0x15, 0x17 }, 4 }, // '6'  : 0b11111, 0b10101, 0b10111
        { '7' , { 0x13, 0x14, 0x18 }, 4 }, // '7'  : 0b10011, 0b10100, 0b11000
        { '8',  { 0x1F, 0x15, 0x1F }, 4 }, // '8'  : 0b11111, 0b10101, 0b11111
        { '9',  { 0x1D, 0x15, 0x1F }, 4 }, // '9'  : 0b11101, 0b10101, 0b11111
        { '0',  { 0x1F, 0x15, 0x1F }, 4 }, // '0'  : 0b11111, 0b10101, 0b11111
        { '-',  { 0x04, 0x04, 0x04 }, 4 }, // '-'  : 0b00100, 0b00100, 0b00100
        { '=',  { 0x0A, 0x0A, 0x0A }, 4 }, // '='  : 0b01010, 0b01010, 0b01010
        { '[',  { 0x1F, 0x11, 0x11 }, 4 }, // '['  : 0b11111, 0b10001, 0b10001
        { ']',  { 0x11, 0x11, 0x1F }, 4 }, // ']'  : 0b10001, 0b10001, 0b11111
        { '\\', { 0x18, 0x04, 0x03 }, 4 }, // '\\' : 0b11000, 0b00100, 0b00011
        { ';' , { 0x01, 0x0A, 0x00 }, 3 }, // ';'  : 0b00001, 0b01010, 0b00000
        { '\'', { 0x00, 0x18, 0x00 }, 4 }, // '\'' : 0b00000, 0b11000, 0b00000
        { ',' , { 0x01, 0x02, 0x00 }, 3 }, // ','  : 0b00001, 0b00010, 0b00000
        { '.',  { 0x01, 0x00, 0x00 }, 2 }, // '.'  : 0b00000, 0b00001, 0b00000
        { '/' , { 0x03, 0x04, 0x18 }, 4 }, // '/'  : 0b00011, 0b00100, 0b11000
        
        // --- Symboles shiftés (ligne 6) ---
        { '~' , { 0x02, 0x06, 0x04 }, 4 }, // '~'  : 0b00010, 0b00110, 0b00100
        { '!',  { 0x1D, 0x00, 0x00 }, 2 }, // '!'  : 0b00000, 0b11101, 0b00000
        { '@' , { 0x0E, 0x11, 0x0D }, 4 }, // '@'  : 0b01110, 0b10001, 0b01101
        { '#' , { 0x1F, 0x0A, 0x1F }, 4 }, // '#'  : 0b11111, 0b01010, 0b11111
        { '$' , { 0x0A, 0x1F, 0x16 }, 4 }, // '$'  : 0b01010, 0b11111, 0b10110
        { '%' , { 0x13, 0x04, 0x19 }, 4 }, // '%'  : 0b10011, 0b00100, 0b11001
        { '^',  { 0x08, 0x10, 0x08 }, 4 }, // '^'  : 0b01000, 0b10000, 0b01000
        { '&' , { 0x0A, 0x1D, 0x17 }, 4 }, // '&'  : 0b01010, 0b11101, 0b10111
        { '*' , { 0x14, 0x08, 0x14 }, 4 }, // '*'  : 0b10100, 0b01000, 0b10100
        { '(',  { 0x0E, 0x11, 0x00 }, 3 }, // '('  : 0b01110, 0b10001, 0b00000
        { ')',  { 0x11, 0x0E, 0x00 }, 3 }, // ')'  : 0b00000, 0b10001, 0b01110
        { '_',  { 0x01, 0x01, 0x01 }, 4 }, // '_'  : 0b00001, 0b00001, 0b00001
        { '+',  { 0x04, 0x0E, 0x04 }, 4 }, // '+'  : 0b00100, 0b01110, 0b00100
        { '{' , { 0x04, 0x1B, 0x11 }, 4 }, // '{'  : 0b00100, 0b11011, 0b10001
        { '}' , { 0x11, 0x1B, 0x04 }, 4 }, // '}'  : 0b10001, 0b11011, 0b00100
        { '|',  { 0x1F, 0x00, 0x00 }, 2 }, // '|'  : 0b00000, 0b11111, 0b00000
        { ':',  { 0x0A, 0x00, 0x00 }, 2 }, // ':'  : 0b00000, 0b01010, 0b00000
        { '"',  { 0x18, 0x00, 0x18 }, 4 }, // '"'  : 0b11000, 0b00000, 0b11000
        { '<',  { 0x04, 0x0A, 0x11 }, 4 }, // '<'  : 0b00100, 0b01010, 0b10001
        { '>',  { 0x11, 0x0A, 0x04 }, 4 }, // '>'  : 0b10001, 0b01010, 0b00100
        { '?' , { 0x10, 0x15, 0x1C }, 4 }, // '?'  : 0b10000, 0b10101, 0b11100
    };

    constexpr Glyph3x5 BIG_DIGITS_GLYPHS[] = {
        { '0' , { 0x1F, 0x11, 0x1F }, 4 }, // '0'  : 0b11111, 0b10001, 0b11111
        { '1' , { 0x09, 0x1F, 0x01 }, 4 }, // '1'  : 0b01001, 0b11111, 0b00001
        { '2' , { 0x17, 0x15, 0x1D }, 4 }, // '2'  : 0b10111, 0b10101, 0b11101
        { '3' , { 0x11, 0x15, 0x1F }, 4 }, // '3'  : 0b10001, 0b10101, 0b11111
        { '4' , { 0x1C, 0x04, 0x1F }, 4 }, // '4'  : 0b11100, 0b00100, 0b11111
        { '5' , { 0x1D, 0x15, 0x17 }, 4 }, // '5'  : 0b11101, 0b10101, 0b10111
        { '6' , { 0x1F, 0x15, 0x17 }, 4 }, // '6'  : 0b11111, 0b10101, 0b10111
        { '7' , { 0x10, 0x13, 0x1C }, 4 }, // '7'  : 0b10000, 0b10011, 0b11100
        { '8' , { 0x1F, 0x15, 0x1F }, 4 }, // '8'  : 0b11111, 0b10101, 0b11111
        { '9' , { 0x1D, 0x15, 0x1F }, 4 }, // '9'  : 0b11101, 0b10101, 0b11111 

        { '-',  { 0x04, 0x04, 0x04 }, 4 }, // '-'  : 0b00100, 0b00100, 0b00100
        { '.',  { 0x04, 0x00, 0x00 }, 2 }, // '.'  : 0b00100, 0b00100, 0b00100. 
        { ':' , { 0x0A, 0x00, 0x00 }, 2 }, // ':'  : 0b00000, 0b01010, 0b00000
    };

    constexpr Font3x5 FULL_3X5 = {
        FULL_GLYPHS,
        sizeof(FULL_GLYPHS) / sizeof(FULL_GLYPHS[0]),
        3,
        5,
        4
    };

    constexpr Font3x5 BIG_DIGITS_3X5 = {
        BIG_DIGITS_GLYPHS,
        sizeof(BIG_DIGITS_GLYPHS) / sizeof(BIG_DIGITS_GLYPHS[0]),
        3,
        5,
        4
    };
}


namespace text {
    const Font3x5* currentFont = &fonts::FULL_3X5;

    void setFont(const Font3x5& font) {
        currentFont = &font;
    }

    const Font3x5& getFont() {
        return currentFont ? *currentFont : fonts::FULL_3X5;
    }
    
    namespace {
        const Glyph3x5* findGlyph(char c, const Font3x5& font) {
            if (!font.glyphs) return nullptr;
            for (size_t i = 0; i < font.count; ++i) {
                if (font.glyphs[i].ch == c) {
                    return &font.glyphs[i];
                }
            }
            return nullptr;
        }
    }

    void drawChar(char c, int x, int y, CRGB fontColor, CRGB backColor, const Font3x5& font) {
        const Glyph3x5* glyph = findGlyph(c, font);
        if (!glyph) return;

        // -- FONT 3x5 --
        for (uint8_t col = 0; col < 3; col++) {
            for (uint8_t row = 0; row < 5; row++) {

                if (glyph->cols[col] & (1 << (4 - row))) {
                    setPixel(x + col, y + row, fontColor);
                } else if (backColor != CRGB::Black) {
                    setPixel(x + col, y + row, backColor);
                }
            }
        }
    }


    static uint8_t charAdvance(char c, const Font3x5& font) {
        const Glyph3x5* glyph = findGlyph(c, font);
        if (glyph) {
            return glyph->advanceX;
        }
        // Par exemple pour un espace ' ' ou un caractère inconnu :
        return font.advanceX;
    }

    static int measureStringWidth(const char* str, const Font3x5& font) {
        if (!str) return 0;
        int width = 0;
        while (*str) {
            width += charAdvance(*str, font);
            ++str;
        }
        return width;
    }

    void drawString(const char* str, int x, int y, CRGB fontColor, CRGB backColor, const Font3x5& font) {
        if (!str) return;
        
        if (backColor != CRGB::Black) fill_solid(leds, NUM_LEDS, backColor);

        int cursorX = x;
        while (*str) {
            drawChar(*str, cursorX, y, fontColor, backColor, font);
            cursorX += charAdvance(*str, font);
            ++str;
        }
    }

    void drawCenterString(const char* str, CRGB fontColor, CRGB backColor, const Font3x5& font) {
        if (!str) return;
        
        if (backColor != CRGB::Black) fill_solid(leds, NUM_LEDS, backColor);

        int textWidth = measureStringWidth(str, font);
        int x = (MATRIX_W - (textWidth - 1)) / 2;
        int y = (MATRIX_H - font.height) / 2; 
        drawString(str, x, y, fontColor, backColor, font);
    }

    void drawScrollingText(const char* str, int y, CRGB fontColor, CRGB backColor, uint32_t frame, const Font3x5& font) {
        if (!str) return;
        
        if (backColor != CRGB::Black) fill_solid(leds, NUM_LEDS, backColor);

        int x = MATRIX_W;
        int textWidth = measureStringWidth(str, font);
        int scrollX = x - (frame % (textWidth + MATRIX_W));
        drawString(str, scrollX, y, fontColor, backColor, font);
        

    }
}