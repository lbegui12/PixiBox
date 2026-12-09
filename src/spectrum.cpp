#include "spectrum.h"

#include <math.h>
#include "matrix.h"

namespace spectrum {
namespace {

uint8_t gamma8[256];

// Calcule une valeur moyenne/max sur une plage de bins [startBin, endBin[
uint8_t bandLevel(const uint8_t* bins, size_t length, size_t startBin, size_t endBin) {
  if (startBin >= length) return 0;
  if (endBin <= startBin) endBin = startBin + 1;
  if (endBin > length) endBin = length;

  uint32_t sum = 0;
  uint8_t peak = 0;
  size_t count = 0;

  for (size_t b = startBin; b < endBin; b++) {
    const uint8_t v = bins[b];
    sum += v;
    if (v > peak) peak = v;
    count++;
  }

  if (count == 0) return 0;
  // Mélange moyenne + crête pour garder de la pêche sur les transitoires
  const uint8_t avg = (uint8_t)(sum / count);
  return (uint8_t)((avg * 2 + peak) / 3);
}


// Convertit une teinte (0..255) du spectre visible (rouge -> violet) en CRGB avec gamma
CRGB spectrumColor(uint8_t hue, uint8_t brightness) {
  // Dans FastLED, CHSV(hue, 255, val) parcourt l'arc-en-ciel :
  // 0 = rouge, ~32 = orange, ~64 = jaune, ~96 = vert, ~128 = aqua/cyan, ~160 = bleu, ~192 = violet
  CRGB c;
  hsv2rgb_rainbow(CHSV(hue, 255, brightness), c);
  return CRGB(gamma8[c.r], gamma8[c.g], gamma8[c.b]);
}

// Convertit une teinte (0..255) du spectre visible (rouge -> violet) en CRGB avec gamma
CRGB spectrogramColor(uint8_t hue, uint8_t brightness) {
  // Dans FastLED, CHSV(hue, 255, val) parcourt l'arc-en-ciel :
  // 0 = rouge, ~32 = orange, ~64 = jaune, ~96 = vert, ~128 = aqua/cyan, ~160 = bleu, ~192 = violet
  CRGB c;
  
  hsv2rgb_rainbow(CHSV((uint8_t)(((uint16_t)(255 - brightness) * 160U) / 255U), 255, 255), c);
  return CRGB(gamma8[c.r], gamma8[c.g], gamma8[c.b]);
}


constexpr size_t MAX_TIME = MATRIX_W;
constexpr size_t MAX_BANDS = MATRIX_H;

uint8_t history[MAX_TIME][MAX_BANDS] = {};
bool historyInitialized = false;

constexpr int MIN_IN = 20;
constexpr int MAX_IN = 200;

void pushSpectrogramColumn(const uint8_t* bandValues, size_t timeCols, size_t bands) {
  if (!historyInitialized) {
    memset(history, 0, sizeof(history));
    historyInitialized = true;
  }

  // Décale vers la gauche : la colonne t récupère ce qui était à sa droite (t + 1)
  for (size_t t = 0; t + 1 < timeCols; t++) {
    for (size_t b = 0; b < bands; b++) {
      history[t][b] = history[t + 1][b];
    }
  }

  // Insère l'instant présent tout à droite
  for (size_t b = 0; b < bands; b++) {
    history[timeCols - 1][b] = bandValues[b];
  }
}

}  // namespace



void begin() {
  for (int i = 0; i < 256; i++) {
    gamma8[i] = (uint8_t)(powf(i / 255.0f, 2.2f) * 255.0f + 0.5f);
  }
}

// Affiche un spectre audio en temps réel sur la matrice LED a partir d'un
// tableau de niveaux de frequence (`bins`, valeurs 0..255 sur `length` bacs).
// Les bacs sont regroupes en colonnes sur une echelle logarithmique (pour
// favoriser les graves et mediums), convertis en hauteur de barre, puis
// colores le long du spectre lumineux avec correction gamma avant `FastLED.show()`.
// Retourne `true` si la trame a ete traitee, `false` si les donnees sont invalides.
bool showSpectrum(const uint8_t* bins, size_t length) {
    
    if (!bins || length < 4) return false;

    FastLED.clear();

    const size_t cols = MATRIX_W;
    const size_t minBin = 3;
    const size_t maxBin = min<size_t>(length - 1, (length * 3) / 4);
    const float ratio = (float)maxBin / (float)minBin;

    for (size_t col = 0; col < cols; col++) {
        // Répartition logarithmique des bins (de bin 1 pour éviter le DC offset à 0, jusqu'à la fin)
        const float t0 = (float)col / (float)cols;
        const float t1 = (float)(col + 1) / (float)cols;

        const size_t b0 = (size_t)roundf(minBin * powf(ratio, t0));
        const size_t b1 = max<size_t>(b0 + 1, (size_t)roundf(minBin * powf(ratio, t1)));

        const uint8_t rawLevel = bandLevel(bins, length, b0, b1);

        // Léger gain progressif vers les aigus pour équilibrer l'énergie du spectre
        const float colProgress = (cols > 1) ? ((float)col / (float)(cols - 1)) : 0.0f;
        const float tiltGain = 1.0f + 0.35f * powf(colProgress, 1.5f);
        const int boosted = min(255, (int)roundf(rawLevel * tiltGain));

        // Hauteur allumée sur la matrice (0..MATRIX_H)
        const int activeRows = (int)roundf((boosted / 255.0f) * MATRIX_H);

        // Couleur du spectre lumineux selon la colonne (gauche = rouge/chaud, droite = bleu/violet)
        const uint8_t hue = (uint8_t)((col * 200) / max<size_t>(1, cols - 1));

        for (int row = 0; row < activeRows; row++) {
            // Dégradé de luminosité vers le haut de la barre
            const uint8_t val = 255 ; // (row == activeRows - 1) ? 255 : 190;
            // Si row = 0 est en haut sur ta matrice, remplace `row` par `(MATRIX_H - 1 - row)`
            const int y = (MATRIX_H - 1) - row;
            leds[XY((int)col, y)] = spectrumColor(hue, val);
        }
    }

    FastLED.show();
    return true;
}




bool showSpectrogram(const uint8_t* bins, size_t length) {
    if (!bins || length < 4) return false;

    const size_t timeCols = MATRIX_W;
    const size_t bands = MATRIX_H;
    const size_t minBin = 2;
    const size_t maxBin = min<size_t>(length - 1, (length * 4) / 5);
    const float ratio = (float)maxBin / (float)minBin;

    uint8_t currentBands[MATRIX_H] = {};

    // Chaque bande b (0..bands-1) correspond a une plage de frequences en log
    for (size_t b = 0; b < bands; b++) {
        const float t0 = (float)b / (float)bands;
        const float t1 = (float)(b + 1) / (float)bands;

        const size_t b0 = (size_t)roundf(minBin * powf(ratio, t0));
        const size_t b1 = max<size_t>(b0 + 1, (size_t)roundf(minBin * powf(ratio, t1)));

        uint8_t rawLevel = bandLevel(bins, length, b0, b1);
        if (rawLevel < 18) rawLevel = 0;

        const float bandProgress = (bands > 1) ? ((float)b / (float)(bands - 1)) : 0.0f;
        const float tiltGain = 1.0f + 0.35f * powf(bandProgress, 1.5f);
        currentBands[b] = (uint8_t)min(255, (int)roundf(rawLevel * tiltGain));
    }

    pushSpectrogramColumn(currentBands, timeCols, bands);
    FastLED.clear();

    for (size_t t = 0; t < timeCols; t++) {
        // t = timeCols - 1 (present) est a droite (x = MATRIX_W - 1) et defile vers x = 0
        const int x = (int)t;
        for (size_t b = 0; b < bands; b++) {
            const uint8_t raw = history[t][b];

            int scaled = (((int)raw - MIN_IN) * 255) / (MAX_IN - MIN_IN);
            const uint8_t val = (uint8_t)constrain(scaled, 0, 255);

            // b = 0 (graves) en bas (y = MATRIX_H - 1), b = bands - 1 (aigus) en haut (y = 0)
            const int y = (int)(bands - 1 - b);
            const uint8_t hue = (uint8_t)((b * 200) / max<size_t>(1, bands - 1));
            leds[XY(x, y)] = spectrogramColor(hue, val);
        }
    }

    FastLED.show();
    return true;
}





}  // namespace spectrum