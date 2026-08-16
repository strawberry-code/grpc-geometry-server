/*
 * Suite unit per l'hash e la verifica della password (nodo F03, coppia RED di
 * F04).
 *
 * Contratto (A10, A15; geo_auth.h): PBKDF2-HMAC-SHA256 via libcrypto, salt
 * casuale 16 byte per utente, stringa PHC autoconsistente
 * "pbkdf2-sha256$<iterazioni>$<salt_b64>$<hash_b64>", iterazioni configurabili
 * (default 600.000, count basso nei test per i budget di A14), password 8..128
 * byte senza composizione (ogni byte ammesso), repository che non vede mai la
 * password in chiaro (campo opaco in geo_store, D03).
 *
 * La suite verifica:
 *  - il formato PHC atteso e un hash verificabile: hash + verifica con la stessa
 *    password -> GEO_OK, password diversa -> GEO_ERR_NOT_FOUND (round-trip);
 *  - salt diverso per utenti diversi: due hash della stessa password differiscono;
 *  - iterazioni configurabili: il count passato è riflesso nella stringa PHC;
 *  - una verifica INDIPENDENTE del derivato contro libcrypto (PKCS5_PBKDF2_HMAC,
 *    EVP_sha256): prova che l'hash non sia solo autoconsistente ma sia
 *    PBKDF2-HMAC-SHA256 vero (M3.1; il prefisso "pbkdf2-sha256" da solo non
 *    basterebbe a escludere un derivato sbagliato condiviso da hash e verifica);
 *  - che il repository non riceva mai la password in chiaro: un utente seminato
 *    con l'hash PHC si ritrova con lo stesso campo opaco, e la password non ne è
 *    sottostringa;
 *  - password ai limiti (8 e 128 byte) e con byte binari (ogni byte ammesso, A10);
 *  - rifiuti di input: password fuori [8,128] byte o NULL, buffer di uscita NULL
 *    o troppo piccolo, PHC malformato -> GEO_ERR_INVALID_ARG (M1.5).
 *
 * Il confronto a tempo costante (M2.4, CRYPTO_memcmp) è un vincolo di design:
 * il test lo rende visibile solo indirettamente (round-trip), la garanzia sta
 * nel contratto di implementazione in geo_auth.h (A15).
 *
 * Stato RED atteso con lo stub di F03 (src/geo/geo_auth.c, entrambe le funzioni
 * restituiscono GEO_ERR_INVALID_ARG): falliscono per asserzione i test di
 * accettazione (Expected 0 Was 1: GEO_OK contro GEO_ERR_INVALID_ARG=1), mentre i
 * test di rifiuto passano già. F04 implementa geo_auth.c per portare a verde.
 *
 * Runner della suite: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2). Isolamento: nessuno stato condiviso; lo store del test
 * di persistenza è creato e distrutto nel test stesso.
 */

#include "unity.h"
#include "geo_auth.h"
#include "geo_store.h"

#include <openssl/evp.h>  /* PKCS5_PBKDF2_HMAC, EVP_sha256 (verifica indipendente) */

#include <stdio.h>        /* snprintf */
#include <stdlib.h>       /* strtoul */
#include <string.h>       /* memchr, strchr, strncmp, strstr, strlen */

void setUp(void);
void tearDown(void);

void setUp(void)
{
}

void tearDown(void)
{
}

/* ------------------------------------------------------------- helper */

/* Decodifica un carattere base64 RFC 4648, oppure -1 se non è valido. */
static int b64_value(unsigned char c)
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

/* Decodifica base64 (RFC 4648, padding '=' opzionale) in out[0, out_cap).
 * Restituisce il numero di byte scritti. Stoppa al primo carattere non base64. */
static size_t b64_decode(const char *in, size_t in_len,
                         unsigned char *out, size_t out_cap)
{
    uint32_t accum = 0;
    int bits = 0;
    size_t out_len = 0;
    size_t i;

    if (in == NULL || out == NULL) {
        return 0;
    }
    for (i = 0; i < in_len; ++i) {
        int v;

        if (in[i] == '=') {
            break;
        }
        v = b64_value((unsigned char)in[i]);
        if (v < 0) {
            break;
        }
        accum = (uint32_t)((accum << 6) | (uint32_t)v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (out_len < out_cap) {
                out[out_len++] = (unsigned char)((accum >> bits) & 0xffu);
            }
        }
    }
    return out_len;
}

/* Scompone una stringa PHC "pbkdf2-sha256$<iter>$<salt_b64>$<hash_b64>" (A10).
 * Restituisce 1 se la struttura è valida (prefisso giusto, iterazioni numeriche
 * e > 0, salt e hash non vuoti), 0 altrimenti. I campi salt/hash puntano dentro
 * phc (non terminati a NUL per il salt: usare le lunghezze). */
static int parse_phc(const char *phc, uint32_t *iterations_out,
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

/* ------------------------------------------------------------- formato */

/* L'hash produce una stringa PHC col formato atteso (A10): prefisso
 * pbkdf2-sha256, quattro campi separati da '$', iterazioni numeriche uguali al
 * count passato, salt e hash non vuoti e senza '$'. La password non compare né
 * come stringa né come sottostringa (il repository non vede la password in
 * chiaro neanche nella forma hashata). */
static void test_hash_produce_phc_formato_atteso(void)
{
    static const unsigned char pw[] = "hunter2!";
    char phc[GEO_AUTH_PHC_MAX + 1];
    const char *salt_s;
    const char *hash_s;
    size_t salt_len;
    size_t hash_len;
    uint32_t iter;

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_hash_password(pw, strlen((const char *)pw), 1000,
                                             phc, sizeof phc));
    TEST_ASSERT_TRUE(parse_phc(phc, &iter, &salt_s, &salt_len, &hash_s, &hash_len));
    TEST_ASSERT_EQUAL_UINT32(1000, iter);
    TEST_ASSERT_NULL(memchr(salt_s, '$', salt_len));
    TEST_ASSERT_NULL(memchr(hash_s, '$', hash_len));
    TEST_ASSERT_NOT_EQUAL_STRING((const char *)pw, phc);
    TEST_ASSERT_NULL(strstr(phc, (const char *)pw));
}

/* ----------------------------------------------------------- round-trip */

/* Hash + verifica con la stessa password -> GEO_OK; password diversa (stessa
 * lunghezza) -> GEO_ERR_NOT_FOUND (anti-enumerazione A10). */
static void test_hash_verifica_roundtrip(void)
{
    static const unsigned char pw[] = "hunter2!";
    static const unsigned char wrong[] = "HUNTER2!";
    char phc[GEO_AUTH_PHC_MAX + 1];

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_hash_password(pw, strlen((const char *)pw), 1000,
                                             phc, sizeof phc));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_verify_password(phc, pw, strlen((const char *)pw)));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_auth_verify_password(phc, wrong, strlen((const char *)wrong)));
}

/* Salt diverso per utenti diversi (A10): due hash della stessa password
 * differiscono, perché ogni chiamata genera un salt casuale nuovo. */
static void test_salt_diverso_per_utenti(void)
{
    static const unsigned char pw[] = "hunter2!";
    char phc1[GEO_AUTH_PHC_MAX + 1];
    char phc2[GEO_AUTH_PHC_MAX + 1];

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_hash_password(pw, strlen((const char *)pw), 1000,
                                             phc1, sizeof phc1));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_hash_password(pw, strlen((const char *)pw), 1000,
                                             phc2, sizeof phc2));
    TEST_ASSERT_NOT_EQUAL_STRING(phc1, phc2);
}

/* Iterazioni configurabili (A14): il count passato all'hash è riflesso nel
 * campo iterazioni della stringa PHC. */
static void test_iterazioni_riflesse_nel_phc(void)
{
    static const unsigned char pw[] = "hunter2!";
    char phc[GEO_AUTH_PHC_MAX + 1];
    const char *salt_s;
    const char *hash_s;
    size_t salt_len;
    size_t hash_len;
    uint32_t iter;

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_hash_password(pw, strlen((const char *)pw), 12345,
                                             phc, sizeof phc));
    TEST_ASSERT_TRUE(parse_phc(phc, &iter, &salt_s, &salt_len, &hash_s, &hash_len));
    TEST_ASSERT_EQUAL_UINT32(12345, iter);
}

/* Verifica indipendente del derivato contro libcrypto (Genchi Genbutsu): si
 * scompone la stringa PHC, si decodificano salt e hash, e si ricalcola PBKDF2-
 * HMAC-SHA256 con le stesse iterazioni. Il derivato ricalcolato deve coincidere
 * con l'hash salvato. Prova che l'hash è PBKDF2-HMAC-SHA256 vero, non solo
 * autoconsistente (M3.1: un hash e una verifica entrambi sbagliati allo stesso
 * modo passerebbero il round-trip ma non questo test). */
static void test_hash_e_pbkdf2_sha256_verificabile(void)
{
    static const unsigned char pw[] = "hunter2!";
    unsigned char salt[GEO_AUTH_SALT_BYTES];
    unsigned char stored[GEO_AUTH_HASH_BYTES];
    unsigned char derived[GEO_AUTH_HASH_BYTES];
    const char *salt_s;
    const char *hash_s;
    size_t salt_len;
    size_t hash_len;
    size_t salt_dec;
    size_t hash_dec;
    char phc[GEO_AUTH_PHC_MAX + 1];
    uint32_t iter;
    int ok;

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_hash_password(pw, strlen((const char *)pw), 1000,
                                             phc, sizeof phc));
    TEST_ASSERT_TRUE(parse_phc(phc, &iter, &salt_s, &salt_len, &hash_s, &hash_len));

    salt_dec = b64_decode(salt_s, salt_len, salt, sizeof salt);
    hash_dec = b64_decode(hash_s, hash_len, stored, sizeof stored);
    TEST_ASSERT_EQUAL_UINT(GEO_AUTH_SALT_BYTES, (unsigned)salt_dec);
    TEST_ASSERT_EQUAL_UINT(GEO_AUTH_HASH_BYTES, (unsigned)hash_dec);

    ok = PKCS5_PBKDF2_HMAC((const char *)pw, (int)strlen((const char *)pw),
                           salt, (int)salt_dec, (int)iter, EVP_sha256(),
                           (int)sizeof derived, derived);
    TEST_ASSERT_TRUE(ok == 1);
    TEST_ASSERT_EQUAL_MEMORY(stored, derived, sizeof derived);
}

/* ---------------------------------------------------- repository (D03) */

/* Il repository non riceve mai la password in chiaro (A10, D03): un utente
 * seminato con l'hash PHC si ritrova nel record lo stesso campo opaco, e la
 * password non ne è sottostringa. È il flusso che F06 seguirà alla registrazione
 * (hash prima, poi insert del solo password_hash). */
static void test_store_non_vede_password_in_chiaro(void)
{
    static const unsigned char pw[] = "hunter2!";
    geo_store_user u;
    geo_store_user found;
    geo_store *store;
    char phc[GEO_AUTH_PHC_MAX + 1];

    store = geo_store_create(NULL);
    TEST_ASSERT_NOT_NULL(store);

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_hash_password(pw, strlen((const char *)pw), 1000,
                                             phc, sizeof phc));

    u = (geo_store_user){ 0 };
    u.id.value = (uint64_t)77;
    snprintf(u.username, sizeof u.username, "%s", "alice");
    snprintf(u.password_hash, sizeof u.password_hash, "%s", phc);
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_insert(store, &u, &u));

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_find_by_username(store, "alice", &found));
    TEST_ASSERT_EQUAL_STRING(phc, found.password_hash);
    TEST_ASSERT_NULL(strstr(found.password_hash, (const char *)pw));

    geo_store_destroy(store);
}

/* ------------------------------------------------------------ limiti */

/* Password ai limiti dello schema (A10): 8 e 128 byte. Il contenuto non è mai
 * ispezionato; per la massima si usano byte arbitrari (non solo testuali). */
static void test_hash_password_limiti_min_max(void)
{
    unsigned char pw_min[GEO_AUTH_PASSWORD_MIN];
    unsigned char pw_max[GEO_AUTH_PASSWORD_MAX];
    char phc[GEO_AUTH_PHC_MAX + 1];
    size_t i;

    for (i = 0; i < sizeof pw_min; ++i) {
        pw_min[i] = (unsigned char)('a' + i);
    }
    for (i = 0; i < sizeof pw_max; ++i) {
        pw_max[i] = (unsigned char)(i % 251);
    }

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_hash_password(pw_min, sizeof pw_min, 1000,
                                             phc, sizeof phc));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_verify_password(phc, pw_min, sizeof pw_min));

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_hash_password(pw_max, sizeof pw_max, 1000,
                                             phc, sizeof phc));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_verify_password(phc, pw_max, sizeof pw_max));
}

/* Password con byte binari (bytes proto3, A10): 8 byte non testuali, incluso
 * lo 0x00. Hash e verifica devono trattarli come byte qualunque. */
static void test_hash_password_binaria_byte_qualunque(void)
{
    static const unsigned char pw[GEO_AUTH_PASSWORD_MIN] = {
        0x00, 0x01, 0x7f, 0x80, 0xfe, 0xff, 0x2e, 0x2d
    };
    char phc[GEO_AUTH_PHC_MAX + 1];

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_hash_password(pw, sizeof pw, 1000, phc, sizeof phc));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_auth_verify_password(phc, pw, sizeof pw));
}

/* ------------------------------------------------------------ rifiuti */

/* Hash: rifiuto di password fuori [8,128] byte o NULL e di buffer di uscita
 * NULL o troppo piccolo (M1.5, A07): GEO_ERR_INVALID_ARG, il contenuto della
 * password non è mai ispezionato. */
static void test_hash_rifiuta_password_fuori_range(void)
{
    unsigned char pw7[GEO_AUTH_PASSWORD_MIN - 1];
    unsigned char pw129[GEO_AUTH_PASSWORD_MAX + 1];
    char phc[GEO_AUTH_PHC_MAX + 1];
    size_t i;

    for (i = 0; i < sizeof pw7; ++i) {
        pw7[i] = (unsigned char)'x';
    }
    for (i = 0; i < sizeof pw129; ++i) {
        pw129[i] = (unsigned char)'x';
    }

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_auth_hash_password(pw7, sizeof pw7, 1000, phc, sizeof phc));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_auth_hash_password(pw129, sizeof pw129, 1000, phc, sizeof phc));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_auth_hash_password(NULL, 8, 1000, phc, sizeof phc));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_auth_hash_password(pw7, 0, 1000, phc, sizeof phc));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_auth_hash_password(pw7, 8, 1000, NULL, sizeof phc));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_auth_hash_password(pw7, 8, 1000, phc, 0));
}

/* Verifica: rifiuto di input NULL, password fuori range e PHC malformato
 * (prefisso errato, campo mancante, iterazioni non numeriche) -> INVALID_ARG. */
static void test_verify_rifiuta_input_null_o_phc_malformato(void)
{
    static const unsigned char pw[] = "hunter2!";

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_verify_password(NULL, pw, 8));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_verify_password("", pw, 8));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_auth_verify_password("pbkdf2-sha256$1000$AAAA$BBBB", NULL, 8));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_auth_verify_password("pbkdf2-sha256$1000$AAAA$BBBB", pw, 0));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_auth_verify_password("pbkdf2-sha256$1000$AAAA$BBBB", pw, 7));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_verify_password("non-valida", pw, 8));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_auth_verify_password("pbkdf2-sha256$abc$AAAA$BBBB", pw, 8));
}

/* ------------------------------------------------------------- runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_hash_produce_phc_formato_atteso);
    RUN_TEST(test_hash_verifica_roundtrip);
    RUN_TEST(test_salt_diverso_per_utenti);
    RUN_TEST(test_iterazioni_riflesse_nel_phc);
    RUN_TEST(test_hash_e_pbkdf2_sha256_verificabile);
    RUN_TEST(test_store_non_vede_password_in_chiaro);
    RUN_TEST(test_hash_password_limiti_min_max);
    RUN_TEST(test_hash_password_binaria_byte_qualunque);
    RUN_TEST(test_hash_rifiuta_password_fuori_range);
    RUN_TEST(test_verify_rifiuta_input_null_o_phc_malformato);
    return UNITY_END();
}
