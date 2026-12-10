#include "log.h"

LogPrint Log;

static portMUX_TYPE verrou = portMUX_INITIALIZER_UNLOCKED;

void LogPrint::ajouter(char c) {
    tampon_[total_ % TAILLE] = c;
    total_++;
}

size_t LogPrint::write(const uint8_t* donnees, size_t taille) {
    if (Serial) Serial.write(donnees, taille);

    portENTER_CRITICAL(&verrou);
    for (size_t i = 0; i < taille; i++) {
        // Horodatage (secondes depuis le démarrage) en début de chaque ligne
        if (debutLigne_ && donnees[i] != '\n' && donnees[i] != '\r') {
            char prefixe[16];
            const uint32_t ms = millis();
            const int n = snprintf(prefixe, sizeof(prefixe), "[%4lu.%01lu] ",
                                   (unsigned long)(ms / 1000), (unsigned long)((ms % 1000) / 100));
            for (int k = 0; k < n; k++) ajouter(prefixe[k]);
            debutLigne_ = false;
        }
        ajouter((char)donnees[i]);
        if (donnees[i] == '\n') debutLigne_ = true;
    }
    portEXIT_CRITICAL(&verrou);
    return taille;
}

size_t LogPrint::write(uint8_t c) { return write(&c, 1); }

bool LogPrint::lire(uint32_t depuis, String& sortie, uint32_t& suivant) const {
    // Allocation avant le verrou (pas de malloc en section critique) : la place
    // réservée suffit pour tout le tampon, donc `+=` ne réalloue jamais ensuite.
    sortie.reserve(TAILLE + 1);
    portENTER_CRITICAL(&verrou);
    const uint32_t fin = total_;
    const uint32_t plusAncien = (fin > TAILLE) ? fin - TAILLE : 0;
    // Curseur du futur (la carte a redémarré depuis) ou déjà écrasé : on repart du début
    const bool perdu = (depuis > fin) || (depuis < plusAncien);
    uint32_t debut = perdu ? plusAncien : depuis;
    // Si on repart au milieu d'une ligne, on saute jusqu'à la ligne suivante
    if (perdu && debut > 0) {
        while (debut < fin && tampon_[debut % TAILLE] != '\n') debut++;
        if (debut < fin) debut++;
    }
    for (uint32_t i = debut; i < fin; i++) sortie += tampon_[i % TAILLE];
    suivant = fin;
    portEXIT_CRITICAL(&verrou);
    return perdu;
}
