#include "tls13.h"

#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/ssl.h>

#ifndef HAVE_SNI
#error "wolfSSL doit être compilé avec HAVE_SNI (voir build_flags dans platformio.ini)"
#endif

namespace {

constexpr uint32_t DELAI_MS = 10000;
WOLFSSL_CTX* contexte = nullptr;

// wolfSSL ignore le réseau Arduino : on lui fournit la lecture/écriture du socket
int recevoir(WOLFSSL*, char* donnees, int taille, void* ctx) {
    WiFiClient* socket = static_cast<WiFiClient*>(ctx);
    const uint32_t depart = millis();
    while (!socket->available()) {
        if (!socket->connected()) return WOLFSSL_CBIO_ERR_CONN_CLOSE;
        if (millis() - depart > DELAI_MS) return WOLFSSL_CBIO_ERR_TIMEOUT;
        delay(1);
    }
    return socket->read(reinterpret_cast<uint8_t*>(donnees), taille);
}

int envoyer(WOLFSSL*, char* donnees, int taille, void* ctx) {
    const int n = static_cast<WiFiClient*>(ctx)->write(reinterpret_cast<const uint8_t*>(donnees), taille);
    return n > 0 ? n : WOLFSSL_CBIO_ERR_CONN_CLOSE;
}

}  // namespace

bool Tls13::ouvrir(const char* hote, uint16_t port) {
    fermer();
    echec = AUCUN;

    if (!contexte) {
        wolfSSL_Init();
        contexte = wolfSSL_CTX_new(wolfTLSv1_3_client_method());
        if (!contexte) {
            echec = MEMOIRE;
            return false;
        }
        wolfSSL_CTX_set_verify(contexte, WOLFSSL_VERIFY_NONE, nullptr);
        wolfSSL_SetIORecv(contexte, recevoir);
        wolfSSL_SetIOSend(contexte, envoyer);
    }

    if (!socket.connect(hote, port, DELAI_MS)) {
        Serial.printf("[TLS] %s : connexion TCP impossible\n", hote);
        echec = TCP;
        return false;
    }

    ssl = wolfSSL_new(contexte);
    if (!ssl) {
        Serial.println("[TLS] mémoire insuffisante (wolfSSL_new)");
        echec = MEMOIRE;
        socket.stop();
        return false;
    }
    wolfSSL_SetIOReadCtx(ssl, &socket);
    wolfSSL_SetIOWriteCtx(ssl, &socket);
    wolfSSL_UseSNI(ssl, WOLFSSL_SNI_HOST_NAME, hote, strlen(hote));  // exigé par Cloudflare

    if (wolfSSL_connect(ssl) != WOLFSSL_SUCCESS) {
        char erreur[80];
        wolfSSL_ERR_error_string_n(wolfSSL_get_error(ssl, 0), erreur, sizeof(erreur));
        Serial.printf("[TLS] %s : échec de la négociation (%s)\n", hote, erreur);
        fermer();
        echec = NEGOCIATION;
        return false;
    }
    return true;
}

void Tls13::fermer() {
    if (ssl) {
        wolfSSL_shutdown(ssl);
        wolfSSL_free(ssl);
        ssl = nullptr;
    }
    socket.stop();
    debut = fin = 0;
}

// Déchiffre le paquet suivant dans le tampon (attend jusqu'à DELAI_MS)
bool Tls13::remplir() {
    if (!ssl) return false;
    // En TLS 1.3 le serveur envoie des messages post-négociation (tickets de
    // session) : wolfSSL_read peut les consommer et renvoyer WANT_READ sans
    // données applicatives. Ce n'est pas une fin de flux : on réessaie.
    for (int essai = 0; essai < 20; essai++) {
        const int n = wolfSSL_read(ssl, tampon, sizeof(tampon));
        if (n > 0) {
            debut = 0;
            fin = n;
            return true;
        }
        const int err = wolfSSL_get_error(ssl, n);
        if (err != WOLFSSL_ERROR_WANT_READ && err != WOLFSSL_ERROR_WANT_WRITE) return false;
    }
    return false;
}

int Tls13::available() {
    if (debut < fin) return fin - debut;
    if (!ssl) return 0;
    if (wolfSSL_pending(ssl) > 0 || socket.available()) return remplir() ? fin - debut : 0;
    return 0;
}

int Tls13::read() {
    if (debut >= fin && !remplir()) return -1;
    return tampon[debut++];
}

int Tls13::peek() {
    if (debut >= fin && !remplir()) return -1;
    return tampon[debut];
}

size_t Tls13::write(const uint8_t* donnees, size_t taille) {
    if (!ssl) return 0;
    const int n = wolfSSL_write(ssl, donnees, taille);
    return n > 0 ? n : 0;
}
