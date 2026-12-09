// src/effects/test_text.cpp
#include "effects.h"
#include "../matrix.h"
#include "../text.h"

namespace {

void begin() {
  // remise à zéro de l'état (optionnel : mettre nullptr dans la structure)
}

void update(uint32_t frame) {
    FastLED.clear();

    static constexpr char ALL_CHARS[] = "Tu fais quoi Nicolaaaaaaas ????! ";
      // "ABCDEFGHIJKLM"
      // "NOPQRSTUVWXYZ"
      // "abcdefghijklm"
      // "nopqrstuvwxyz"
      // "`1234567890-=[]\\;',./"
      // "~!@#$%^&*()_+{}|:\"<>?";
    
    uint8_t step = (frame / 100) % 3;
    CRGB fontColor =  (step == 0) ? CRGB::Red :
                      (step == 1) ? CRGB::Green :
                                    CRGB::Blue;
    text::drawScrollingText(ALL_CHARS, 2, fontColor, CRGB::Black, frame, fonts::FULL_3X5);
  
    FastLED.show();
}

}  // namespace

const Animation effects::testText = {
    "test-text",        // identifiant (sauvegarde des réglages)
    "Test Text",        // nom affiché
    "🪶",               // icône
    AnimType::Effect,
    begin, update, nullptr};