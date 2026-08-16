/*
 * Suite unit per il login e il token (nodo F07, coppia RED di F08).
 *
 * Contratto (A10, A15; geo_session.h, geo_contract_auth.h, geo_auth.h):
 *  - il login con credenziali corrette emette un token opaco valido (hex
 *    64 caratteri, risolve l'id utente);
 *  - password errata e username inesistente sono indistinguibili (stesso
 *    GEO_ERR_NOT_FOUND, anti-enumerazione A10/M2.3, UNAUTHENTICATED al filo);
 *  - un token non valido o scaduto è rifiutato a ogni uso (M3.2/O3.1);
 *  - token diversi per login diversi; il token è opaco, non contiene l'id in
 *    chiaro (A10);
 *  - il flusso completo: registrazione (hash via geo_auth_hash_password, F04)
 *    -> login -> uso del token risolve l'id utente.
 *
 * La suite esercita il layer auth C che F08 implementerà:
 *  - la verifica della password al login, geo_contract_login (adapter di E09):
 *    oggi confronta i byte presentati col campo password_hash come placeholder
 *    (E08/E09); F08 lo aggancia alla verifica PBKDF2 di F04
 *    (geo_auth_verify_password) e aggiunge la PBKDF2 fittizia per gli username
 *    inesistenti. L'handler gRPC auth_login di F08 (E10) compone esattamente la
 *    sequenza qui sotto: geo_contract_login per le credenziali, poi
 *    geo_store_user_find_by_username per l'id opaco, poi geo_session_issue.
 *  - lo store sessioni, geo_session (src/geo/geo_session.h): token opachi 32
 *    byte hex TTL 24h (issue/validate), consumato dall'interceptor F10.
 *
 * Stato RED atteso con lo stub di F07 (src/geo/geo_session.c: issue restituisce
 * GEO_ERR_INVALID_ARG, validate GEO_ERR_NOT_FOUND) e con l'adapter di E09 che
 * non verifica ancora la PBKDF2: falliscono per asserzione i test che esigono
 * l'emissione di un token (issue -> Expected 0 Was 1) e il login con utente
 * hashato PHC (Expected 0 Was 2: il confronto placeholder dell'adapter fallisce
 * sulla stringa PHC). Passano già i test di rifiuto uniforme e di input NULL.
 * F08 implementa lo store sessioni e aggancia la PBKDF2 al login per portare
 * la suite a verde.
 *
 * Runner: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2). Isolamento: ogni test apre store e sessioni freschi
 * (setUp) e li chiude (tearDown), nessuno stato condiviso.
 */

#include "unity.h"
#include "geo_contract_auth.h" /* geo_contract_login, geo_contract_login_request */
#include "geo_store.h"         /* geo_store, geo_store_user (porta D01) */
#include "geo_auth.h"          /* geo_auth_hash_password (F04) */
#include "geo_session.h"       /* store sessioni/token (F07/F08) */

#include <stdio.h>    /* snprintf */
#include <string.h>   /* strlen, strcmp */
#include <time.h>     /* time, time_t */

void setUp(void);
void tearDown(void);

static geo_store *store;
static geo_session *session;

void setUp(void)
{
    store = geo_store_create(NULL);
    TEST_ASSERT_NOT_NULL(store);
    session = geo_session_create();
    TEST_ASSERT_NOT_NULL(session);
}

void tearDown(void)
{
    geo_session_destroy(session);
    geo_store_destroy(store);
}

/* ---------------------------------------------------------------- helper */

/* Inserisce un utente con la password hashata via geo_auth_hash_password (F04):
 * è la "registrazione" a livello unit, perché il percorso gRPC di registrazione
 * (F06) non è bloccante per questo nodo. Il count di iterazioni è basso (1000)
 * per i budget di A14; il default di produzione resta 600.000 (A10). */
static void seed_user_with_hash(uint64_t id, const char *username,
                                const char *password)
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

/* Compone una LoginRequest da username e password (testo): i byte e la
 * lunghezza derivano da strlen. */
static void make_login_req(geo_contract_login_request *req,
                           const char *username, const char *password)
{
    *req = (geo_contract_login_request){ 0 };
    req->username = username;
    req->password = (const unsigned char *)password;
    req->password_len = strlen(password);
}

/* Login + risoluzione dell'id: è la sequenza esatta che l'handler auth_login di
 * F08 comporrà (geo_contract_login per le credenziali, find_by_username per
 * l'id opaco). Restituisce lo stato del login; su successo *out_id è l'id
 * dell'utente. */
static geo_status login_and_get_id(const char *username, const char *password,
                                   geo_owner_id *out_id)
{
    geo_contract_login_request req;
    geo_store_user user;
    geo_status st;

    make_login_req(&req, username, password);
    st = geo_contract_login(&req, store);
    if (st != GEO_OK) {
        return st;
    }
    st = geo_store_user_find_by_username(store, username, &user);
    if (st != GEO_OK) {
        return st;
    }
    *out_id = user.id;
    return GEO_OK;
}

/* Un token valido è esattamente 64 caratteri hex minuscoli (A10). */
static int is_hex_token(const char *token)
{
    size_t i;

    if (strlen(token) != GEO_SESSION_TOKEN_HEX_LEN) {
        return 0;
    }
    for (i = 0; i < GEO_SESSION_TOKEN_HEX_LEN; ++i) {
        char c = token[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            return 0;
        }
    }
    return 1;
}

/* ------------------------------------------------------ flusso completo */

/* Il flusso completo (A10, UC-02): utente registrato con hash PHC via F04,
 * login con credenziali corrette, emissione del token e suo uso (validate che
 * risolve l'id utente). Con l'adapter di E09 (placeholder sul password_hash)
 * il login su un utente hashato PHC fallisce (Expected 0 Was 2): F08 aggancia
 * la verifica PBKDF2. Con lo stub sessioni l'emissione fallisce (Expected 0
 * Was 1). */
static void test_flusso_completo_registrazione_login_token(void)
{
    char token[GEO_SESSION_TOKEN_BUF_LEN];
    geo_owner_id uid;
    geo_owner_id resolved;

    seed_user_with_hash(1001, "alice", "hunter2!");

    TEST_ASSERT_EQUAL(GEO_OK, login_and_get_id("alice", "hunter2!", &uid));
    /* uid è riempito da login_and_get_id sopra (assert GEO_OK). clang-analyzer
     * non modella l'abort del macro TEST_ASSERT_EQUAL e percorre il path in cui
     * il login fallisce e uid.value resta non inizializzato: falso positivo. */
    TEST_ASSERT_EQUAL_UINT64(1001, uid.value); // NOLINT(clang-analyzer-core.CallAndMessage)

    TEST_ASSERT_EQUAL(GEO_OK,
        geo_session_issue(session, uid, time(NULL), token, sizeof token));
    TEST_ASSERT_TRUE(is_hex_token(token));

    TEST_ASSERT_EQUAL(GEO_OK,
        geo_session_validate(session, token, time(NULL), &resolved));
    TEST_ASSERT_EQUAL_UINT64(1001, resolved.value);
}

/* --------------------------------------------------- anti-enumerazione */

/* Anti-enumerazione del login (A10, M2.3): username inesistente e password
 * errata restituiscono lo STESSO status (GEO_ERR_NOT_FOUND, UNAUTHENTICATED al
 * filo). La proprietà è assertita sull'esito di dominio; la parità di tempo la
 * garantisce F08 con la PBKDF2 fittizia per gli username inesistenti (vincolo
 * di design, M2.4). */
static void test_login_indistinguibile_sconosciuto_e_password_errata(void)
{
    geo_contract_login_request req;
    geo_status st_unknown;
    geo_status st_wrong;

    seed_user_with_hash(1001, "alice", "hunter2!");

    make_login_req(&req, "bob", "hunter2!");       /* username inesistente */
    st_unknown = geo_contract_login(&req, store);

    make_login_req(&req, "alice", "wrongpass");    /* password errata (9 byte) */
    st_wrong = geo_contract_login(&req, store);

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, st_unknown);
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, st_wrong);
    TEST_ASSERT_EQUAL(st_unknown, st_wrong);
}

/* ------------------------------------------------------- token: forma */

/* Il token è opaco (A10): 64 caratteri hex minuscoli, e non è la codifica hex
 * dell'id utente (una materializzazione banale dell'identità sarebbe
 * distinguibile e romperebbe l'opacità). La non-uguaglianza è deterministica
 * (l'hex zero-padded dell'id è fisso; il token è random fresco a ogni issue). */
static void test_token_opaco_senza_id_in_chiaro(void)
{
    char token[GEO_SESSION_TOKEN_BUF_LEN];
    char hex_id[GEO_SESSION_TOKEN_BUF_LEN];
    geo_owner_id uid;

    uid.value = 1001;
    TEST_ASSERT_EQUAL(GEO_OK,
        geo_session_issue(session, uid, (time_t)1000, token, sizeof token));

    TEST_ASSERT_TRUE(is_hex_token(token));

    snprintf(hex_id, sizeof hex_id, "%064llx", (unsigned long long)uid.value);
    TEST_ASSERT_NOT_EQUAL_STRING(hex_id, token);
}

/* Token diversi per login diversi (A10): utenti diversi hanno token diversi, e
 * due login dello stesso utente producono token diversi (randomicità fresca,
 * nessun riuso di sessione). */
static void test_token_diversi_per_login_diversi(void)
{
    char token_alice[GEO_SESSION_TOKEN_BUF_LEN];
    char token_bob[GEO_SESSION_TOKEN_BUF_LEN];
    char token_alice2[GEO_SESSION_TOKEN_BUF_LEN];
    geo_owner_id uid;

    uid.value = 1001;
    TEST_ASSERT_EQUAL(GEO_OK,
        geo_session_issue(session, uid, (time_t)1000, token_alice, sizeof token_alice));

    uid.value = 1002;
    TEST_ASSERT_EQUAL(GEO_OK,
        geo_session_issue(session, uid, (time_t)1000, token_bob, sizeof token_bob));
    TEST_ASSERT_NOT_EQUAL_STRING(token_alice, token_bob);

    uid.value = 1001;
    TEST_ASSERT_EQUAL(GEO_OK,
        geo_session_issue(session, uid, (time_t)1001, token_alice2, sizeof token_alice2));
    TEST_ASSERT_NOT_EQUAL_STRING(token_alice, token_alice2);
}

/* ----------------------------------------------------- token: scadenza */

/* Il token ha nascita, vita e morte (A10, T1): valido alla stessa epoca e un
 * istante prima del TTL, scaduto al raggiungimento del TTL (now >= expires_at)
 * e a ogni uso successivo (O3.1/M3.2). L'orologio è esplicito (time_t now),
 * così la scadenza si verifica senza aspettare 24 ore. */
static void test_token_scaduto_rifiutato_a_ogni_uso(void)
{
    char token[GEO_SESSION_TOKEN_BUF_LEN];
    geo_owner_id uid;
    geo_owner_id resolved;
    time_t issue_now = (time_t)1000000;
    time_t ttl = (time_t)GEO_SESSION_TTL_SECONDS;

    uid.value = 1001;
    TEST_ASSERT_EQUAL(GEO_OK,
        geo_session_issue(session, uid, issue_now, token, sizeof token));

    TEST_ASSERT_EQUAL(GEO_OK,
        geo_session_validate(session, token, issue_now, &resolved));
    TEST_ASSERT_EQUAL_UINT64(1001, resolved.value);

    TEST_ASSERT_EQUAL(GEO_OK,
        geo_session_validate(session, token, issue_now + ttl - 1, &resolved));

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
        geo_session_validate(session, token, issue_now + ttl, &resolved));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
        geo_session_validate(session, token, issue_now + ttl + 1, &resolved));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
        geo_session_validate(session, token, issue_now + ttl + (time_t)86400, &resolved));
}

/* ------------------------------------------------- token: rifiuti validi */

/* Token sconosciuto, malformato (lunghezza errata) o vuoto: rifiuto uniforme
 * GEO_ERR_NOT_FOUND (M3.2), lo stesso status di quello scaduto: nessuna
 * distinzione osservabile, UNAUTHENTICATED al filo. È un guard: con lo stub di
 * F07 (validate -> NOT_FOUND per ogni token non-NULL) passa già. */
static void test_token_sconosciuto_o_malformato_rifiutato(void)
{
    geo_owner_id resolved;

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
        geo_session_validate(session,
                             "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
                             (time_t)1000, &resolved));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
        geo_session_validate(session, "deadbeef", (time_t)1000, &resolved));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
        geo_session_validate(session, "", (time_t)1000, &resolved));
}

/* --------------------------------------------------- rifiuti input NULL */

/* issue: NULL su sess, token_out o cap sotto il budget -> INVALID_ARG (errore
 * di programmazione, STANDARD-C.md §4). Guard: passa con lo stub. */
static void test_session_issue_rifiuta_input_null(void)
{
    geo_owner_id uid;
    char token[GEO_SESSION_TOKEN_BUF_LEN];

    uid.value = 1001;
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
        geo_session_issue(NULL, uid, (time_t)1000, token, sizeof token));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
        geo_session_issue(session, uid, (time_t)1000, NULL, sizeof token));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
        geo_session_issue(session, uid, (time_t)1000, token,
                          GEO_SESSION_TOKEN_HEX_LEN));
}

/* validate: NULL su sess, token o out -> INVALID_ARG (errore di programmazione).
 * Guard: passa con lo stub (che rispetta i NULL). */
static void test_session_validate_rifiuta_input_null(void)
{
    geo_owner_id resolved;
    const char *t = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_session_validate(NULL, t, (time_t)1000, &resolved));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_session_validate(session, NULL, (time_t)1000, &resolved));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_session_validate(session, t, (time_t)1000, NULL));
}

/* ------------------------------------------------------------ runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_flusso_completo_registrazione_login_token);
    RUN_TEST(test_login_indistinguibile_sconosciuto_e_password_errata);
    RUN_TEST(test_token_opaco_senza_id_in_chiaro);
    RUN_TEST(test_token_diversi_per_login_diversi);
    RUN_TEST(test_token_scaduto_rifiutato_a_ogni_uso);
    RUN_TEST(test_token_sconosciuto_o_malformato_rifiutato);
    RUN_TEST(test_session_issue_rifiuta_input_null);
    RUN_TEST(test_session_validate_rifiuta_input_null);
    return UNITY_END();
}
