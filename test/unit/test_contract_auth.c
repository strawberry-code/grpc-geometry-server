/*
 * Suite contract per lo schema credenziali (nodo E08, coppia RED di E09).
 *
 * Contratto (A10, A07; auth.proto, package geometry.v1):
 *  - una username valida (3..32 caratteri del charset [a-z0-9_.-]) e una password
 *    valida (8..128 byte, ogni byte ammesso) sono accettate al confine: register
 *    e login restituiscono GEO_OK;
 *  - rifiuti di schema (un geo_status non GEO_OK, INVALID_ARGUMENT al filo, A07):
 *    username troppo corta/lunga o con un carattere fuori charset, password
 *    troppo corta/lunga, payload NULL (req, store, username, password);
 *  - mapping nel layer auth (A10): la registrazione con username duplicato ->
 *    GEO_ERR_CONFLICT (il confine gRPC lo mappa su ALREADY_EXISTS, A10/F06);
 *    il login con credenziali non valide -> GEO_ERR_NOT_FOUND UNIFORME per
 *    username inesistente e password errata (anti-enumerazione: stesso status,
 *    il confine gRPC mappa su UNAUTHENTICATED, A10/A07).
 *
 * Il layer auth è esercitato contro la porta repository (fake di D03,
 * geo::store_fake): i test di login seminano l'utente con un hash PHC reale
 * della password (geo_auth_hash_password di F04, count basso per i budget di
 * A14), perché l'adapter verifica le credenziali con la PBKDF2 di F04
 * (geo_auth_verify_password), non più confrontando i byte come il placeholder
 * di E08/E09. La registrazione non persiste (è del servizio F05/F06): questo
 * adapter valida lo schema e l'univocità dello username.
 *
 * Stato RED atteso con lo stub di E08 (geo_contract_register e geo_contract_login
 * che restituiscono sempre GEO_ERR_INVALID_ARG): falliscono per asserzione i
 * test di accettazione (Expected 0 Was 1), il duplicato (Expected 9 Was 1:
 * GEO_ERR_CONFLICT) e il login non valido (Expected 2 Was 1: GEO_ERR_NOT_FOUND);
 * passano già i test di rifiuto schema. E09 implementa gli adapter per portare a
 * verde l'accettazione e il mapping.
 *
 * Runner della suite: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2). Isolamento: ogni test apre un backend fresco (setUp) e
 * lo chiude (tearDown), nessuno stato condiviso.
 */

#include "unity.h"
#include "geo_contract_auth.h"
#include "geo_auth.h"   /* geo_auth_hash_password (F04): seme degli utenti di login */
#include "geo_store.h"

#include <stdio.h>
#include <string.h>

void setUp(void);
void tearDown(void);

static geo_store *store;

void setUp(void)
{
    store = geo_store_create(NULL);
    TEST_ASSERT_NOT_NULL(store);
}

void tearDown(void)
{
    geo_store_destroy(store);
}

/* ---------------------------------------------------------------- helper */

/* Inserisce direttamente un utente nel repository (fake D03): base per i test
 * di login e per il duplicato di register. La password è hashata con
 * geo_auth_hash_password (F04, count basso per i budget di A14), perché
 * l'adapter di login la verifica con la PBKDF2 di F04: il repository riceve la
 * sola stringa PHC opaca, mai la password in chiaro (A10/D03). */
static void seed_user(uint64_t id, const char *username, const char *password)
{
    geo_store_user u;
    geo_store_user out;
    char phc[GEO_AUTH_PHC_MAX + 1];

    TEST_ASSERT_EQUAL(GEO_OK,
        geo_auth_hash_password((const unsigned char *)password,
                               strlen(password), 1000u, phc, sizeof phc));
    u = (geo_store_user){ 0 };
    u.id.value = id;
    snprintf(u.username, sizeof u.username, "%s", username);
    snprintf(u.password_hash, sizeof u.password_hash, "%s", phc);
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_insert(store, &u, &out));
}

/* Compone una RegisterRequest dal nome e dalla password (testo). La password è
 * un C-string: i byte e la lunghezza derivano da strlen. */
static void make_register_req(geo_contract_register_request *req,
                              const char *username, const char *password)
{
    *req = (geo_contract_register_request){ 0 };
    req->username = username;
    req->password = (const unsigned char *)password;
    req->password_len = strlen(password);
}

/* Compone una LoginRequest, stessa forma. */
static void make_login_req(geo_contract_login_request *req,
                           const char *username, const char *password)
{
    *req = (geo_contract_login_request){ 0 };
    req->username = username;
    req->password = (const unsigned char *)password;
    req->password_len = strlen(password);
}

/* ------------------------------------------------------------- register */

/* Una registrazione con username e password validi è accettata (GEO_OK): lo
 * schema è conforme (A10) e lo username è libero. Con lo stub fallisce su
 * GEO_OK (Expected 0 Was 1). */
static void test_register_accetta_credenziali_valide(void)
{
    geo_contract_register_request req;

    make_register_req(&req, "alice", "hunter2!");
    TEST_ASSERT_EQUAL(GEO_OK, geo_contract_register(&req, store));
}

/* I limiti dello schema sono ammessi: username di 3 e di 32 caratteri del
 * charset, password di 8 e di 128 byte; il charset completo [a-z0-9_.-] incluso
 * (l'username "a_b.c-d" usa _ . e -). */
static void test_register_accetta_limiti_schema(void)
{
    geo_contract_register_request req;
    unsigned char pwd128[GEO_CONTRACT_PASSWORD_MAX];
    size_t i;

    for (i = 0; i < sizeof pwd128; ++i) {
        pwd128[i] = (unsigned char)('a' + (i % 26));
    }

    make_register_req(&req, "abc", "abcdefgh");      /* username min, password 8 */
    TEST_ASSERT_EQUAL(GEO_OK, geo_contract_register(&req, store));

    make_register_req(&req, "a_b.c-d", "hunter2!");  /* charset completo [a-z0-9_.-] */
    TEST_ASSERT_EQUAL(GEO_OK, geo_contract_register(&req, store));

    req = (geo_contract_register_request){ 0 };      /* username 32, password 128 */
    req.username = "abcdefghijklmnopqrstuvwxyz012345";
    req.password = pwd128;
    req.password_len = sizeof pwd128;
    TEST_ASSERT_EQUAL(GEO_OK, geo_contract_register(&req, store));
}

/* La password è un bytes proto3: ogni byte è ammesso (A10), la validazione è
 * solo di lunghezza. Una password di 8 byte con byte non testuali (incluso lo
 * 0x00) è accettata. */
static void test_register_accetta_password_byte_qualunque(void)
{
    geo_contract_register_request req;
    static const unsigned char bin[GEO_CONTRACT_PASSWORD_MIN] = {
        0x00, 0x01, 0x7f, 0x80, 0xfe, 0xff, 0x2e, 0x2d
    };

    req = (geo_contract_register_request){ 0 };
    req.username = "bob";
    req.password = bin;
    req.password_len = sizeof bin;
    TEST_ASSERT_EQUAL(GEO_OK, geo_contract_register(&req, store));
}

/* Username più corta del minimo dello schema, 3 caratteri (qui 2), o vuota (0,
 * stringa proto3 assente che collassa su ""): rifiutata (A10), INVALID_ARGUMENT
 * al filo. La vuota è un vettore distinto da NULL: un adapter che gestisce NULL
 * ma non "" lascerebbe passare il campo assente. */
static void test_register_rifiuta_username_troppo_corta(void)
{
    geo_contract_register_request req;

    make_register_req(&req, "ab", "hunter2!");   /* 2 caratteri */
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(&req, store));

    make_register_req(&req, "", "hunter2!");     /* vuota = campo assente (proto3) */
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(&req, store));
}

/* Username più lunga del massimo dello schema, 32 caratteri (qui 33): rifiutata
 * (A10). */
static void test_register_rifiuta_username_troppo_lunga(void)
{
    geo_contract_register_request req;

    make_register_req(&req, "abcdefghijklmnopqrstuvwxyz0123456", "hunter2!");
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(&req, store));
}

/* Username con un carattere fuori charset [a-z0-9_.-]: rifiutata (A10, F01).
 * Si provano il maiuscolo (Alice), il simbolo (alice!), lo spazio (ali ce) e il
 * non-ASCII (àlice in UTF-8, byte 0xc3 0xa0): nessuno è nel charset. */
static void test_register_rifiuta_username_carattere_fuori_charset(void)
{
    geo_contract_register_request req;

    make_register_req(&req, "Alice", "hunter2!");
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(&req, store));

    make_register_req(&req, "alice!", "hunter2!");
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(&req, store));

    make_register_req(&req, "ali ce", "hunter2!");
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(&req, store));

    make_register_req(&req, "\xc3\xa0lice", "hunter2!");
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(&req, store));
}

/* Password più corta di GEO_CONTRACT_PASSWORD_MIN (7 byte) o vuota (0 byte,
 * bytes proto3 assente): rifiutata (A10). */
static void test_register_rifiuta_password_troppo_corta(void)
{
    geo_contract_register_request req;

    make_register_req(&req, "alice", "hunter2");     /* 7 byte */
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(&req, store));

    make_register_req(&req, "alice", "");            /* 0 byte = campo assente (proto3) */
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(&req, store));
}

/* Password più lunga di GEO_CONTRACT_PASSWORD_MAX (129 byte): rifiutata (A10). */
static void test_register_rifiuta_password_troppo_lunga(void)
{
    geo_contract_register_request req;
    unsigned char pwd[GEO_CONTRACT_PASSWORD_MAX + 1];
    size_t i;

    for (i = 0; i < sizeof pwd; ++i) {
        pwd[i] = (unsigned char)('a' + (i % 26));
    }
    req = (geo_contract_register_request){ 0 };
    req.username = "alice";
    req.password = pwd;
    req.password_len = sizeof pwd;
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(&req, store));
}

/* Payload NULL: req, store, username e password NULL sono rifiutati con
 * GEO_ERR_INVALID_ARG (A07). */
static void test_register_rifiuta_payload_null(void)
{
    geo_contract_register_request req;

    make_register_req(&req, "alice", "hunter2!");

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(NULL, store));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(&req, NULL));

    req.username = NULL;
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(&req, store));

    make_register_req(&req, "alice", "hunter2!");
    req.password = NULL;
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_register(&req, store));
}

/* Username duplicato alla registrazione: lo username è già nel repository, la
 * registrazione è rifiutata con GEO_ERR_CONFLICT (il confine gRPC lo mappa su
 * ALREADY_EXISTS, A10/F06: limite dichiarato dell'anti-enumerazione). Lo schema
 * è valido: è l'univocità a fallire. Con lo stub fallisce (Expected 9 Was 1). */
static void test_register_rifiuta_username_duplicato(void)
{
    geo_contract_register_request req;

    seed_user(1001, "alice", "hunter2!");
    make_register_req(&req, "alice", "hunter2!");
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT, geo_contract_register(&req, store));
}

/* ---------------------------------------------------------------- login */

/* Login con credenziali valide (username esistente e password corrispondente):
 * accettato (GEO_OK). L'utente è seminato con l'hash PHC della password (F04),
 * che la verifica PBKDF2 dell'adapter deve accettare. Con lo stub fallisce
 * (Expected 0 Was 1). */
static void test_login_accetta_credenziali_valide(void)
{
    geo_contract_login_request req;

    seed_user(1001, "alice", "hunter2!");
    make_login_req(&req, "alice", "hunter2!");
    TEST_ASSERT_EQUAL(GEO_OK, geo_contract_login(&req, store));
}

/* Login con username inesistente: GEO_ERR_NOT_FOUND (il confine gRPC mappa su
 * UNAUTHENTICATED, A10/A07). */
static void test_login_rifiuta_username_sconosciuto(void)
{
    geo_contract_login_request req;

    make_login_req(&req, "bob", "hunter2!");
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, geo_contract_login(&req, store));
}

/* Login con password errata per un utente esistente: GEO_ERR_NOT_FOUND, lo
 * STESSO status dello username inesistente (anti-enumerazione A10: la risposta
 * non rivela se l'utente esiste). */
static void test_login_rifiuta_password_errata(void)
{
    geo_contract_login_request req;

    seed_user(1001, "alice", "hunter2!");
    make_login_req(&req, "alice", "wrongpass");   /* 9 byte, schema valido */
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, geo_contract_login(&req, store));
}

/* Anti-enumerazione (A10): lo status per credenziali non valide è identico sia
 * per username inesistente sia per password errata, e non è GEO_OK. È la
 * proprietà che il confine gRPC mappa in UNAUTHENTICATED uniforme. */
static void test_login_stesso_status_per_sconosciuto_e_password_errata(void)
{
    geo_contract_login_request req_unknown;
    geo_contract_login_request req_wrong;
    geo_status st_unknown;
    geo_status st_wrong;

    seed_user(1001, "alice", "hunter2!");

    make_login_req(&req_unknown, "bob", "hunter2!");
    st_unknown = geo_contract_login(&req_unknown, store);

    make_login_req(&req_wrong, "alice", "wrongpass");
    st_wrong = geo_contract_login(&req_wrong, store);

    TEST_ASSERT_EQUAL(st_unknown, st_wrong);
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, st_unknown);
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, st_wrong);
}

/* Il login valida lo schema PRIMA del controllo credenziali: uno schema non
 * valido vince sul repository (INVALID_ARG, non NOT_FOUND), anche per un utente
 * esistente. */
static void test_login_rifiuta_schema_non_valido(void)
{
    geo_contract_login_request req;

    seed_user(1001, "alice", "hunter2!");

    make_login_req(&req, "alice", "hunter2");    /* password 7 byte */
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_login(&req, store));

    make_login_req(&req, "", "hunter2!");        /* username vuoto (campo assente) */
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_login(&req, store));

    make_login_req(&req, "ab", "hunter2!");      /* username 2 caratteri */
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_login(&req, store));

    make_login_req(&req, "Alice", "hunter2!");   /* maiuscola fuori charset */
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_login(&req, store));

    make_login_req(&req, "alice", "");           /* password 0 byte (campo assente) */
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_login(&req, store));
}

/* Payload NULL per il login: req, store, username e password NULL -> INVALID_ARG. */
static void test_login_rifiuta_payload_null(void)
{
    geo_contract_login_request req;

    make_login_req(&req, "alice", "hunter2!");

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_login(NULL, store));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_login(&req, NULL));

    req.username = NULL;
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_login(&req, store));

    make_login_req(&req, "alice", "hunter2!");
    req.password = NULL;
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_contract_login(&req, store));
}

/* ------------------------------------------------------------ runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_register_accetta_credenziali_valide);
    RUN_TEST(test_register_accetta_limiti_schema);
    RUN_TEST(test_register_accetta_password_byte_qualunque);
    RUN_TEST(test_register_rifiuta_username_troppo_corta);
    RUN_TEST(test_register_rifiuta_username_troppo_lunga);
    RUN_TEST(test_register_rifiuta_username_carattere_fuori_charset);
    RUN_TEST(test_register_rifiuta_password_troppo_corta);
    RUN_TEST(test_register_rifiuta_password_troppo_lunga);
    RUN_TEST(test_register_rifiuta_payload_null);
    RUN_TEST(test_register_rifiuta_username_duplicato);
    RUN_TEST(test_login_accetta_credenziali_valide);
    RUN_TEST(test_login_rifiuta_username_sconosciuto);
    RUN_TEST(test_login_rifiuta_password_errata);
    RUN_TEST(test_login_stesso_status_per_sconosciuto_e_password_errata);
    RUN_TEST(test_login_rifiuta_schema_non_valido);
    RUN_TEST(test_login_rifiuta_payload_null);
    return UNITY_END();
}
