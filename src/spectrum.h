#pragma once
// Mode "Direct" : la matrice affiche des images envoyées par le navigateur
// (caméra, dessin, photo).
#include <stddef.h>
#include <stdint.h>
#include "config.h"

namespace spectrum {

void begin();

// Affiche `length` bacs de spectre audio (0..255) sur la matrice. Renvoie true si valide.
bool showSpectrum(const uint8_t* bins, size_t length);

bool showSpectrogram(const uint8_t* bins, size_t length);

}  // namespace spectrum
