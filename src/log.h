#pragma once
// Journal du firmware : tout ce qui est écrit avec Log.print/println/printf part
// sur le port série ET est gardé dans un tampon circulaire en mémoire, lisible
// depuis le navigateur sur http://<ip>/log (voir web.cpp).
#include <Arduino.h>

class LogPrint : public Print {
public:
    static constexpr size_t TAILLE = 8192;  // octets gardés en mémoire (≈ 100 lignes)

    size_t write(uint8_t c) override;
    size_t write(const uint8_t* donnees, size_t taille) override;

    // Nombre total d'octets écrits depuis le démarrage (sert de curseur)
    uint32_t total() const { return total_; }

    // Copie dans `sortie` les octets à partir du curseur `depuis`.
    // Renvoie true si `depuis` n'est plus dans le tampon (lignes perdues) ou
    // invalide (redémarrage de la carte) : la lecture repart alors du plus ancien.
    bool lire(uint32_t depuis, String& sortie, uint32_t& suivant) const;

private:
    void ajouter(char c);

    char tampon_[TAILLE];
    uint32_t total_ = 0;
    bool debutLigne_ = true;
};

extern LogPrint Log;
