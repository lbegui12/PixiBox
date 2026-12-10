#pragma once
// Client TLS 1.3 minimal basé sur wolfSSL.
// Nécessaire car l'API PRIM (Cloudflare) n'accepte QUE le TLS 1.3 alors que le
// mbedTLS du noyau Arduino-ESP32 est compilé en TLS 1.2 seulement.
// Le certificat du serveur n'est PAS vérifié (équivalent de setInsecure()).
#include <Arduino.h>
#include <WiFiClient.h>

struct WOLFSSL;

class Tls13 : public Stream {
public:
    ~Tls13() { fermer(); }

    // Étape où la dernière ouverture a échoué (pour le diagnostic)
    enum Echec : uint8_t { AUCUN, TCP, NEGOCIATION, MEMOIRE, DNS };
    Echec echec = AUCUN;

    // ipSecours : adresse IPv4 utilisée si le DNS est en panne et qu'aucune
    // connexion n'a encore réussi (le serveur est choisi par SNI).
    bool ouvrir(const char* hote, uint16_t port = 443, const char* ipSecours = nullptr);
    void fermer();
    bool connecte() const { return ssl != nullptr; }

    int available() override;
    int read() override;
    int peek() override;
    void flush() override {}
    size_t write(uint8_t b) override { return write(&b, 1); }
    size_t write(const uint8_t* donnees, size_t taille) override;

private:
    bool remplir();

    WiFiClient socket;
    WOLFSSL* ssl = nullptr;
    uint8_t tampon[512];
    int debut = 0;
    int fin = 0;
};
