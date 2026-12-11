#include "log.h"
#include "tls13.h"

#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/ssl.h>

#include <WiFi.h>
#include <errno.h>
#include <lwip/netdb.h>
#include <lwip/sockets.h>

#ifndef HAVE_SNI
#error "wolfSSL doit être compilé avec HAVE_SNI (voir build_flags dans platformio.ini)"
#endif

namespace {

constexpr uint32_t DELAI_MS = 10000;
WOLFSSL_CTX* contexte = nullptr;
IPAddress derniereAdresse(0, 0, 0, 0);  // dernière adresse ayant répondu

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

// Résout `hote` en adresses IPv4 (max `maxi`). `code` reçoit le code de getaddrinfo.
int resoudreIPv4(const char* hote, IPAddress* sortie, int maxi, int& code) {
    struct addrinfo indice = {};
    indice.ai_family = AF_INET;
    indice.ai_socktype = SOCK_STREAM;
    struct addrinfo* liste = nullptr;
    code = getaddrinfo(hote, nullptr, &indice, &liste);
    int nb = 0;
    for (struct addrinfo* a = liste; a && nb < maxi; a = a->ai_next) {
        sortie[nb++] = IPAddress(reinterpret_cast<struct sockaddr_in*>(a->ai_addr)->sin_addr.s_addr);
    }
    if (liste) freeaddrinfo(liste);
    return nb;
}

}  // namespace

bool Tls13::ouvrir(const char* hote, uint16_t port, const char* ipSecours) {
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

    // Résolution DNS en IPv4 uniquement (le serveur Cloudflare a aussi des
    // adresses IPv6 que la box n'achemine pas forcément).
    IPAddress adresses[4];
    int codeDns = 0;
    int nb = resoudreIPv4(hote, adresses, 4, codeDns);

    if (nb == 0) {
        // La box annonce parfois un serveur DNS en IPv6 (code 202 = EAI_FAIL) :
        // on force des serveurs IPv4 (la box elle-même, puis Cloudflare) et on réessaie.
        Log.printf("[TLS] %s : résolution DNS impossible (code %d, serveur DNS %s)\n", hote, codeDns,
                   WiFi.dnsIP().toString().c_str());
        WiFi.setDNS(WiFi.gatewayIP(), IPAddress(1, 1, 1, 1));
        Log.printf("[TLS] serveurs DNS IPv4 forcés : %s, 1.1.1.1\n", WiFi.gatewayIP().toString().c_str());
        delay(300);
        nb = resoudreIPv4(hote, adresses, 4, codeDns);
    }

    if (nb == 0) {
        // Dernier recours : dernière adresse qui a répondu, sinon l'adresse de secours
        // fournie par l'appelant (le serveur est choisi par SNI, l'IP exacte importe peu).
        IPAddress secours;
        if (derniereAdresse != IPAddress(0, 0, 0, 0)) {
            adresses[nb++] = derniereAdresse;
            Log.printf("[TLS] repli sur la dernière adresse connue : %s\n", derniereAdresse.toString().c_str());
        } else if (ipSecours && secours.fromString(ipSecours)) {
            adresses[nb++] = secours;
            Log.printf("[TLS] repli sur l'adresse de secours : %s\n", ipSecours);
        } else {
            echec = DNS;
            return false;

        }
    }

    // Essaie chaque adresse (5 s chacune) ; mémorise celle qui répond
    bool connecte = false;
    for (int i = 0; i < nb && !connecte; i++) {
        errno = 0;
        connecte = socket.connect(adresses[i], port, 5000);
        if (!connecte) {
            Log.printf("[TLS] connexion à %s impossible (errno %d, RSSI %d dBm)\n",
                          adresses[i].toString().c_str(), errno, WiFi.RSSI());
            socket.stop();
        } else {
            derniereAdresse = adresses[i];
        }
    }
    if (!connecte) {
        echec = TCP;
        return false;
    }

    ssl = wolfSSL_new(contexte);
    if (!ssl) {
        Log.println("[TLS] mémoire insuffisante (wolfSSL_new)");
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
        Log.printf("[TLS] %s : échec de la négociation (%s)\n", hote, erreur);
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
