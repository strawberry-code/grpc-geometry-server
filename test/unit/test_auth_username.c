/*
 * Suite unit per le regole di validazione dello username (nodo F01, coppia RED
 * di F02).
 *
 * Contratto (A10, A15 M1.4; geo_auth.h): username di 3..32 caratteri del charset
 * [a-z0-9_.-], solo minuscolo e senza normalizzazione del caso; una violazione è
 * un rifiuto di puro schema -> GEO_ERR_INVALID_ARG (INVALID_ARGUMENT al filo,
 * A07). Il campo string proto3 assente collassa su "" (vuota, E08): anche la
 * vuota è un rifiuto.
 *
 * La suite verifica:
 *  - accettazione al limite: 3 caratteri (minimo), 32 caratteri (massimo),
 *    charset completo con punti/underscore/trattini e cifre;
 *  - rifiuti di lunghezza: 1-2 caratteri (troppo corta), 33+ (troppo lunga),
 *    vuota ("", campo proto3 assente);
 *  - rifiuti di charset: maiuscole (niente normalizzazione del caso), spazi,
 *    caratteri accentati (non-ASCII UTF-8) e simboli;
 *  - rifiuto di NULL (pattern M1.8: nessun crash, INVALID_ARG).
 *
 * La funzione è di puro schema: non ha parametro repository, quindi la
 * validazione avviene prima dello store per costruzione (il chiamante la invoca
 * prima di univocità/credenziali). Il duplicato e l'ordine "schema prima del
 * repository" a livello adapter sono coperti dalla suite contract_auth
 * (E08/E09): qui si verifica il predicato di schema puro.
 *
 * Stato RED atteso con lo stub di F01 (src/geo/geo_auth.c:
 * geo_auth_validate_username che restituisce sempre GEO_ERR_INVALID_ARG):
 * falliscono per asserzione i test di accettazione (Expected 0 Was 1: GEO_OK
 * contro GEO_ERR_INVALID_ARG=1), i test di rifiuto passano già. F02 implementa
 * la funzione in geo_auth.c per portare la suite a verde.
 *
 * Runner della suite: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2). Nessuno stato condiviso: la suite non ha setup.
 */

#include "unity.h"
#include "geo_auth.h"

void setUp(void);
void tearDown(void);

void setUp(void)
{
}

void tearDown(void)
{
}

/* ------------------------------------------------------- accettazione */

/* Una username di 3 caratteri (GEO_AUTH_USERNAME_MIN) del charset è accettata:
 * il limite inferiore dello schema (A10). */
static void test_username_accetta_minimo(void)
{
    TEST_ASSERT_EQUAL(GEO_OK, geo_auth_validate_username("abc"));
}

/* Una username di 32 caratteri (GEO_AUTH_USERNAME_MAX) è accettata: 26 lettere
 * minuscole + 6 cifre, il limite superiore dello schema (A10). */
static void test_username_accetta_massimo(void)
{
    TEST_ASSERT_EQUAL(GEO_OK,
        geo_auth_validate_username("abcdefghijklmnopqrstuvwxyz012345"));
}

/* Il charset completo [a-z0-9_.-] è accettato: punti, underscore, trattini e
 * cifre oltre alle minuscole. */
static void test_username_accetta_charset_completo(void)
{
    TEST_ASSERT_EQUAL(GEO_OK, geo_auth_validate_username("a_b.c-d"));
    TEST_ASSERT_EQUAL(GEO_OK, geo_auth_validate_username("user.1-x_2"));
}

/* ---------------------------------------------------------- rifiuti */

/* Username troppo corta: 1 o 2 caratteri, sotto GEO_AUTH_USERNAME_MIN (A10,
 * A15 M1.4). */
static void test_username_rifiuta_troppo_corta(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_validate_username("a"));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_validate_username("ab"));
}

/* Username troppo lunga: 33 caratteri, oltre GEO_AUTH_USERNAME_MAX (A10). */
static void test_username_rifiuta_troppo_lunga(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
        geo_auth_validate_username("abcdefghijklmnopqrstuvwxyz0123456"));
}

/* Username vuota: "" è il campo string proto3 assente che collassa sulla vuota
 * (E08); lunghezza 0 sotto il minimo. */
static void test_username_rifiuta_vuota(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_validate_username(""));
}

/* Maiuscole fuori charset: lo username è solo minuscolo, niente normalizzazione
 * del caso (A10). Una maiuscola in testa o interna è un rifiuto. */
static void test_username_rifiuta_maiuscola(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_validate_username("Alice"));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_validate_username("aliceB"));
}

/* Spazio dentro lo username: carattere fuori charset [a-z0-9_.-]. */
static void test_username_rifiuta_spazio(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_validate_username("ali ce"));
}

/* Carattere accentato non-ASCII ("à" in UTF-8, byte 0xc3 0xa0): fuori charset. */
static void test_username_rifiuta_accentato(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_validate_username("\xc3\xa0lice"));
}

/* Simboli fuori charset: !, @, + e parentesi. */
static void test_username_rifiuta_simboli(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_validate_username("alice!"));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_validate_username("alice@x"));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_validate_username("alice+tag"));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_validate_username("alice()"));
}

/* NULL: rifiuto di puro schema, nessun crash (pattern M1.8, STANDARD-C.md §4.3). */
static void test_username_rifiuta_null(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_auth_validate_username(NULL));
}

/* ------------------------------------------------------------- runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_username_accetta_minimo);
    RUN_TEST(test_username_accetta_massimo);
    RUN_TEST(test_username_accetta_charset_completo);
    RUN_TEST(test_username_rifiuta_troppo_corta);
    RUN_TEST(test_username_rifiuta_troppo_lunga);
    RUN_TEST(test_username_rifiuta_vuota);
    RUN_TEST(test_username_rifiuta_maiuscola);
    RUN_TEST(test_username_rifiuta_spazio);
    RUN_TEST(test_username_rifiuta_accentato);
    RUN_TEST(test_username_rifiuta_simboli);
    RUN_TEST(test_username_rifiuta_null);
    return UNITY_END();
}
