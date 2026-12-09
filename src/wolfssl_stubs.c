// wolfSSL 5.7.2 compilé avec NO_SESSION_CACHE (réglage de user_settings.h de la
// bibliothèque PlatformIO) laisse deux références dans internal.c vers des
// fonctions qui n'existent plus. Elles ne servent qu'au code serveur (reprise de
// session PSK/ticket) : l'ESP32 est uniquement client, elles ne sont jamais
// appelées. Ces stubs ne servent qu'à satisfaire l'édition de liens.
#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/ssl.h>
#include <wolfssl/internal.h>

#ifdef NO_SESSION_CACHE

int TlsSessionCacheGetAndRdLock(const byte* id, const WOLFSSL_SESSION** sess,
                                word32* lockedRow, byte side) {
    (void)id;
    (void)side;
    if (sess) *sess = NULL;
    if (lockedRow) *lockedRow = 0;
    return BAD_FUNC_ARG;
}

void TlsSessionCacheUnlockRow(word32 row) {
    (void)row;
}

#endif
