#include "geo_auth.h"

#include <openssl/evp.h>     /* PKCS5_PBKDF2_HMAC, EVP_sha256, EVP_EncodeBlock (A10) */
#include <openssl/crypto.h>  /* CRYPTO_memcmp (confronto a tempo costante, M2.4) */

#include <inttypes.h>        /* PRIu32: campo iterazioni nella stringa PHC */
#include <stdio.h>           /* snprintf */
#include <stdlib.h>          /* arc4random_buf (salt casuale 16B, A10); strtoul */
#include <string.h>          /* strchr, strncmp, strlen */

/*
 * Implementazione del layer auth (F04, coppia GREEN di F03).
 *
 * Scelte deliberate (contratto A10/A15, geo_auth.h):
 *  - PBKDF2-HMAC-SHA256 via libcrypto (PKCS5_PBKDF2_HMAC, EVP_sha256), la stessa
 *    dipendenza autorizzata da A13 e usata dal test per la verifica indipendente
 *    del derivato. Lunghezza del derivato: GEO_AUTH_HASH_BYTES (32).
 *  - Salt casuale 16 byte per utente via arc4random_buf: ogni chiamata di hash
 *    genera un salt nuovo, quindi due hash della stessa password differiscono
 *    (test_salt_diverso_per_utenti).
 *  - Codifica base64 RFC 4648 (con padding '=') via EVP_EncodeBlock per costruire
 *    la stringa PHC; decodifica con geo_b64_decode (locale, piccola e rigorosa:
 *    rifiuta i caratteri fuori alfabeto) per la verifica.
 *  - Confronto del derivato a tempo costante con CRYPTO_memcmp (M2.4): il tempo
 *    non rivela dove differiscono i byte.
 *  - Iterazioni: il conteggio passato è riflesso nel campo PHC e non è limitato
 *    qui oltre a > 0 (GEO_AUTH_ITERATIONS_DEFAULT lo decide la registrazione F06,
 *    count basso nei test per i budget di A14; qui non c'è default da imporre).
 *
 * Il repository non vede mai la password in chiaro (D03): l'hash produce la sola
 * stringa PHC, che geo_store riceve come campo opaco.
 */

/* Valore di un carattere base64 RFC 4648, oppure -1 se non è dell'alfabeto. */
static int geo_b64_value(unsigned char c)
{
    if (c >= 'A' && c <= 'Z') {
        return (int)(c - 'A');
    }
    if (c >= 'a' && c <= 'z') {
        return (int)(c - 'a' + 26);
    }
    if (c >= '0' && c <= '9') {
        return (int)(c - '0' + 52);
    }
    if (c == '+') {
        return 62;
    }
    if (c == '/') {
        return 63;
    }
    return -1;
}

/*
 * Decodifica base64 RFC 4648 (padding '=' opzionale, solo in coda) in out, con
 * capienza out_cap byte. Restituisce il numero di byte decodificati, oppure
 * (size_t)-1 se in contiene un carattere fuori alfabeto o se out è troppo
 * piccolo. Il chiamante verifica la lunghezza decodificata contro quella attesa
 * (salt 16, hash 32): una stringa PHC malformata fallisce lì (GEO_ERR_INVALID_ARG).
 */
static size_t geo_b64_decode(const char *in, size_t in_len,
                             unsigned char *out, size_t out_cap)
{
    uint32_t accum = 0;
    int bits = 0;
    size_t out_len = 0;
    size_t i;

    if (in == NULL || out == NULL) {
        return (size_t)-1;
    }
    for (i = 0; i < in_len; ++i) {
        int v;
        unsigned char c = (unsigned char)in[i];

        if (c == '=') {
            break;  /* padding in coda, ferma la decodifica */
        }
        v = geo_b64_value(c);
        if (v < 0) {
            return (size_t)-1;  /* carattere non base64: PHC malformato */
        }
        accum = (uint32_t)((accum << 6) | (uint32_t)v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (out_len >= out_cap) {
                return (size_t)-1;
            }
            out[out_len++] = (unsigned char)((accum >> bits) & 0xffu);
        }
    }
    return out_len;
}

/*
 * Scompone una stringa PHC "pbkdf2-sha256$<iter>$<salt_b64>$<hash_b64>" (A10).
 * Restituisce 1 se la struttura è valida (prefisso giusto, iterazioni numeriche
 * e > 0, salt e hash non vuoti), 0 altrimenti. I campi salt/hash puntano dentro
 * phc (il salt non è terminato a NUL: usare le lunghezze).
 */
static int geo_auth_parse_phc(const char *phc, uint32_t *iterations_out,
                              const char **salt_out, size_t *salt_len_out,
                              const char **hash_out, size_t *hash_len_out)
{
    const char *after_prefix;
    const char *sep_iter;
    const char *sep_salt;
    const char *salt;
    const char *hash;
    char *num_end;
    unsigned long parsed_iter;
    size_t algo_len;

    if (phc == NULL) {
        return 0;
    }
    algo_len = strlen(GEO_AUTH_PHC_ALGO);
    if (strncmp(phc, GEO_AUTH_PHC_ALGO, algo_len) != 0 || phc[algo_len] != '$') {
        return 0;
    }
    after_prefix = phc + algo_len;

    sep_iter = strchr(after_prefix + 1, '$');
    if (sep_iter == NULL) {
        return 0;
    }
    sep_salt = strchr(sep_iter + 1, '$');
    if (sep_salt == NULL) {
        return 0;
    }
    salt = sep_iter + 1;
    hash = sep_salt + 1;

    if (salt == sep_salt || *hash == '\0') {  /* campo salt o hash vuoto */
        return 0;
    }

    parsed_iter = strtoul(after_prefix + 1, &num_end, 10);
    if (num_end != sep_iter || parsed_iter == 0 || parsed_iter > 0xffffffffUL) {
        return 0;
    }

    *iterations_out = (uint32_t)parsed_iter;
    *salt_out = salt;
    *salt_len_out = (size_t)(sep_salt - salt);
    *hash_out = hash;
    *hash_len_out = strlen(hash);
    return 1;
}

geo_status geo_auth_hash_password(const unsigned char *password, size_t password_len,
                                  uint32_t iterations,
                                  char *phc_out, size_t phc_cap)
{
    unsigned char salt[GEO_AUTH_SALT_BYTES];
    unsigned char derived[GEO_AUTH_HASH_BYTES];
    /* Budget base64 (RFC 4648): 4 * ceil(n/3) caratteri + NUL. */
    char salt_b64[4 * ((GEO_AUTH_SALT_BYTES + 2) / 3) + 1];
    char hash_b64[4 * ((GEO_AUTH_HASH_BYTES + 2) / 3) + 1];
    int salt_b64_len;
    int hash_b64_len;
    int written;
    int ok;

    if (password == NULL ||
        password_len < GEO_AUTH_PASSWORD_MIN ||
        password_len > GEO_AUTH_PASSWORD_MAX) {
        return GEO_ERR_INVALID_ARG;
    }
    if (iterations == 0 || phc_out == NULL ||
        phc_cap < GEO_AUTH_PHC_MAX + 1) {
        return GEO_ERR_INVALID_ARG;
    }

    arc4random_buf(salt, sizeof salt);

    ok = PKCS5_PBKDF2_HMAC((const char *)password, (int)password_len,
                           salt, GEO_AUTH_SALT_BYTES, (int)iterations,
                           EVP_sha256(), GEO_AUTH_HASH_BYTES, derived);
    if (ok != 1) {
        return GEO_ERR_INVALID_ARG;
    }

    salt_b64_len = EVP_EncodeBlock((unsigned char *)salt_b64, salt, GEO_AUTH_SALT_BYTES);
    if (salt_b64_len <= 0) {
        return GEO_ERR_INVALID_ARG;
    }
    salt_b64[salt_b64_len] = '\0';

    hash_b64_len = EVP_EncodeBlock((unsigned char *)hash_b64, derived, GEO_AUTH_HASH_BYTES);
    if (hash_b64_len <= 0) {
        return GEO_ERR_INVALID_ARG;
    }
    hash_b64[hash_b64_len] = '\0';

    written = snprintf(phc_out, phc_cap, "%s$%" PRIu32 "$%s$%s",
                       GEO_AUTH_PHC_ALGO, iterations, salt_b64, hash_b64);
    if (written < 0 || (size_t)written >= phc_cap) {
        return GEO_ERR_INVALID_ARG;
    }
    return GEO_OK;
}

geo_status geo_auth_verify_password(const char *phc,
                                    const unsigned char *password, size_t password_len)
{
    unsigned char salt[GEO_AUTH_SALT_BYTES];
    unsigned char stored[GEO_AUTH_HASH_BYTES];
    unsigned char derived[GEO_AUTH_HASH_BYTES];
    const char *salt_s;
    const char *hash_s;
    size_t salt_len;
    size_t hash_len;
    size_t salt_dec;
    size_t hash_dec;
    uint32_t iterations;
    int ok;

    if (phc == NULL || password == NULL ||
        password_len < GEO_AUTH_PASSWORD_MIN ||
        password_len > GEO_AUTH_PASSWORD_MAX) {
        return GEO_ERR_INVALID_ARG;
    }
    if (!geo_auth_parse_phc(phc, &iterations, &salt_s, &salt_len, &hash_s, &hash_len)) {
        return GEO_ERR_INVALID_ARG;
    }

    salt_dec = geo_b64_decode(salt_s, salt_len, salt, sizeof salt);
    hash_dec = geo_b64_decode(hash_s, hash_len, stored, sizeof stored);
    if (salt_dec != GEO_AUTH_SALT_BYTES || hash_dec != GEO_AUTH_HASH_BYTES) {
        return GEO_ERR_INVALID_ARG;
    }

    ok = PKCS5_PBKDF2_HMAC((const char *)password, (int)password_len,
                           salt, GEO_AUTH_SALT_BYTES, (int)iterations,
                           EVP_sha256(), GEO_AUTH_HASH_BYTES, derived);
    if (ok != 1) {
        return GEO_ERR_INVALID_ARG;
    }

    if (CRYPTO_memcmp(derived, stored, GEO_AUTH_HASH_BYTES) != 0) {
        /* Password errata: lo STESSO status del login per username inesistente,
         * anti-enumerazione A10 (E09/F08) — il servizio non distingue i due casi. */
        return GEO_ERR_NOT_FOUND;
    }
    return GEO_OK;
}

/* Validazione dello username al confine del layer auth (F02, GREEN di F01;
 * contratto A10/A15 M1.4, geo_auth.h): predicato di puro schema, senza toccare
 * il repository. NULL, lunghezza fuori [GEO_AUTH_USERNAME_MIN,
 * GEO_AUTH_USERNAME_MAX] (3..32, inclusa la vuota = campo proto3 assente, E08)
 * o un carattere fuori charset [a-z0-9_.-] -> GEO_ERR_INVALID_ARG; altrimenti
 * GEO_OK. Solo minuscolo: le maiuscole non sono normalizzate, sono un rifiuto
 * (A10). È la fonte unica di verità dello schema username: l'adapter contract
 * (geo_contract_auth.c) vi delega, così il predicato non vive duplicato al
 * confine.
 * Scelta d'implementazione: strlen una sola volta, poi scansione per indice
 * (niente rientro nel loop; i byte >= 0x80, es. gli UTF-8 accentati, escono
 * dalle comparazioni ASCII e sono rifiutati per costruzione). */
geo_status geo_auth_validate_username(const char *username)
{
    size_t len;
    size_t i;

    if (username == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    len = strlen(username);
    if (len < GEO_AUTH_USERNAME_MIN || len > GEO_AUTH_USERNAME_MAX) {
        return GEO_ERR_INVALID_ARG;
    }
    for (i = 0; i < len; ++i) {
        char c = username[i];
        if (!((c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') ||
              c == '_' || c == '.' || c == '-')) {
            return GEO_ERR_INVALID_ARG;
        }
    }
    return GEO_OK;
}
