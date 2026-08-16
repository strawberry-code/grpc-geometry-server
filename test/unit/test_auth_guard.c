/*
 * Suite unit per la guardia di autenticazione (nodo F09, coppia RED di F10).
 *
 * Contratto (A09, A10, A15; geo_auth_guard.h, geo_session.h):
 *  - ogni RPC protetta senza token è rifiutata (UC-16, M3.2): la guardia agisce
 *    PRIMA dell'esecuzione, nessun effetto collaterale (invariante X3 di A15);
 *  - header malformato (schema non-Bearer, bearer senza token, token non-hex) e
 *    token sconosciuto o scaduto: rifiuto con lo STESSO esito uniforme
 *    GEO_ERR_NOT_FOUND (UNAUTHENTICATED al filo, anti-enumerazione M3.2/O3.1);
 *  - un token valido risolve l'id canonico (geo_owner_id, A09) e autorizza
 *    l'operazione;
 *  - lo schema bearer è case-insensitive (RFC 7235);
 *  - Register/Login (GEO_AUTH_SCOPE_ANON) restano raggiungibili senza token
 *    (E10/A10: unici metodi anonimi);
 *  - input NULL (sess, out_user_id): GEO_ERR_INVALID_ARG (STANDARD-C.md §4).
 *
 * La guardia testata è geo_auth_check_context (src/geo/geo_auth_guard.h): la
 * funzione C che l'interceptor F10 (B07/E14) chiamerà per ogni RPC, con lo
 * scope derivato dal nome del metodo gRPC. La suite esercita la guardia come
 * l'adapter la consumerà (guarded_protected_call: guardia PRIMA dell'handler,
 * operazione solo su GEO_OK), così il test definisce il contratto di aggancio
 * di F10 e verifica il fail-secure (nessuna esecuzione senza identità valida).
 *
 * Stato RED atteso con lo stub di F09 (src/geo/geo_auth_guard.c: rifiuta
 * sempre con GEO_ERR_NOT_FOUND): falliscono per asserzione i test di
 * accettazione (token valido -> Expected 0 Was 1, la guardia non autorizza mai)
 * e di scope ANON (Expected 0 Was 2: la guardia rifiuta anche i metodi anonimi).
 * Passano già i test di rifiuto uniforme e di input NULL (lo stub rispetta i
 * NULL). F10 implementa l'estrazione del bearer, la delega a geo_session_validate
 * e il pass-through ANON per portare la suite a verde.
 *
 * Runner: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2). Isolamento: ogni test apre uno store sessioni fresco
 * (setUp) e lo chiude (tearDown), nessuno stato condiviso fra i test.
 */

#include "unity.h"
#include "geo_auth_guard.h" /* geo_auth_check_context, geo_auth_scope (F09/F10) */
#include "geo_session.h"    /* geo_session_issue (F08): emissione token per i test */

#include <stdio.h>    /* snprintf */
#include <time.h>     /* time_t */

void setUp(void);
void tearDown(void);

static geo_session *session;
static int operation_ran; /* side effect dell'operazione protetta simulata */

void setUp(void)
{
    session = geo_session_create();
    TEST_ASSERT_NOT_NULL(session);
    operation_ran = 0;
}

void tearDown(void)
{
    geo_session_destroy(session);
}

/* ---------------------------------------------------------------- helper */

static void reset_operation(void)
{
    operation_ran = 0;
}

/* Emette un token per l'id utente all'epoca now (F08). */
static void issue_token(geo_owner_id uid, time_t now, char *out, size_t cap)
{
    TEST_ASSERT_EQUAL(GEO_OK, geo_session_issue(session, uid, now, out, cap));
}

/* Compone l'header Authorization "Bearer <token>" (A09/A10). */
static void make_bearer_header(char *out, size_t cap, const char *token)
{
    snprintf(out, cap, "Bearer %s", token);
}

/*
 * Contratto di aggancio F10 (adapter gRPC B07/E14): la guardia è chiamata
 * PRIMA dell'handler; solo su GEO_OK l'operazione protetta viene eseguita e
 * l'id canonico è iniettato nel contesto (A09). Restituisce 1 se l'operazione è
 * stata eseguita, 0 se rifiutata (nessun effetto collaterale, invariante X3).
 */
static int guarded_protected_call(const char *auth_header, time_t now,
                                  geo_owner_id *out_owner)
{
    geo_owner_id resolved;

    if (geo_auth_check_context(session, GEO_AUTH_SCOPE_PROTECTED,
                               auth_header, now, &resolved) != GEO_OK) {
        return 0;          /* rifiutata: l'handler NON viene invocato (X3) */
    }
    *out_owner = resolved; /* id canonico nel contesto (A09) */
    operation_ran = 1;     /* l'operazione protetta viene eseguita */
    return 1;
}

/* ------------------------------------------------- rifiuti: token assente */

/* Nessun header Authorization (token non presentato, M3.2): rifiuto, nessuna
 * esecuzione. Guard: passa con lo stub (che rifiuta tutto). */
static void test_senza_token_rifiutato_senza_esecuzione(void)
{
    geo_owner_id owner;

    TEST_ASSERT_EQUAL(0, guarded_protected_call(NULL, (time_t)1000, &owner));
    TEST_ASSERT_EQUAL(0, operation_ran);
}

/* ---------------------------------------------- rifiuti: header malformato */

/* Header non in forma `Bearer <token>`: schema diverso, bearer senza spazio o
 * senza token, token non-hex. Tutti rifiutati, nessuna esecuzione (M3.2).
 * Guard: passa con lo stub. */
static void test_header_malformato_rifiutato(void)
{
    geo_owner_id owner;
    time_t now = (time_t)1000;

    reset_operation();
    TEST_ASSERT_EQUAL(0, guarded_protected_call("Basic dXNlcjpwYXNz", now, &owner));
    TEST_ASSERT_EQUAL(0, operation_ran);

    reset_operation();
    TEST_ASSERT_EQUAL(0, guarded_protected_call("Bearer", now, &owner));
    TEST_ASSERT_EQUAL(0, operation_ran);

    reset_operation();
    TEST_ASSERT_EQUAL(0, guarded_protected_call("Bearer ", now, &owner));
    TEST_ASSERT_EQUAL(0, operation_ran);

    reset_operation();
    TEST_ASSERT_EQUAL(0, guarded_protected_call("Bearer not-hex-token", now, &owner));
    TEST_ASSERT_EQUAL(0, operation_ran);
}

/* ------------------------------------------- rifiuti: token sconosciuto */

/* Token ben formato (64 hex) ma mai emesso: rifiuto uniforme (M3.2), nessuna
 * esecuzione. Guard: passa con lo stub. */
static void test_token_sconosciuto_rifiutato(void)
{
    char header[GEO_SESSION_TOKEN_BUF_LEN + sizeof("Bearer ")];
    geo_owner_id owner;
    time_t now = (time_t)1000;

    make_bearer_header(header, sizeof header,
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");
    reset_operation();
    TEST_ASSERT_EQUAL(0, guarded_protected_call(header, now, &owner));
    TEST_ASSERT_EQUAL(0, operation_ran);
}

/* ---------------------------------------------------- rifiuti: token scaduto */

/* Token valido alla stessa epoca, scaduto al raggiungimento del TTL e a ogni
 * uso successivo (O3.1/M3.2): rifiuto, nessuna esecuzione. Con lo stub (che
 * rifiuta tutto) fallisce la prima parte, che esige l'autorizzazione: F10
 * implementa la delega a geo_session_validate. */
static void test_token_scaduto_rifiutato(void)
{
    char token[GEO_SESSION_TOKEN_BUF_LEN];
    char header[GEO_SESSION_TOKEN_BUF_LEN + sizeof("Bearer ")];
    geo_owner_id owner;
    geo_owner_id uid;
    time_t issue_now = (time_t)1000000;
    time_t ttl = (time_t)GEO_SESSION_TTL_SECONDS;

    uid.value = 1001;
    issue_token(uid, issue_now, token, sizeof token);
    make_bearer_header(header, sizeof header, token);

    reset_operation();
    TEST_ASSERT_EQUAL(1, guarded_protected_call(header, issue_now, &owner));
    TEST_ASSERT_EQUAL(1, operation_ran);

    reset_operation();
    TEST_ASSERT_EQUAL(0, guarded_protected_call(header, issue_now + ttl, &owner));
    TEST_ASSERT_EQUAL(0, operation_ran);

    reset_operation();
    TEST_ASSERT_EQUAL(0, guarded_protected_call(header, issue_now + ttl + (time_t)86400, &owner));
    TEST_ASSERT_EQUAL(0, operation_ran);
}

/* ---------------------------------------------- uniformità del rifiuto */

/* M3.2/O3.1: token assente, malformato, sconosciuto e scaduto producono lo
 * STESSO status GEO_ERR_NOT_FOUND (UNAUTHENTICATED al filo): nessuna
 * distinzione osservabile (anti-enumerazione). Guard: passa con lo stub (che
 * rifiuta sempre NOT_FOUND). */
static void test_esito_uniforme_tutte_le_modalita(void)
{
    char token[GEO_SESSION_TOKEN_BUF_LEN];
    char header[GEO_SESSION_TOKEN_BUF_LEN + sizeof("Bearer ")];
    geo_owner_id resolved;
    geo_owner_id uid;
    geo_status st_missing;
    geo_status st_malformed;
    geo_status st_unknown;
    geo_status st_expired;
    time_t issue_now = (time_t)1000000;
    time_t ttl = (time_t)GEO_SESSION_TTL_SECONDS;

    st_missing = geo_auth_check_context(session, GEO_AUTH_SCOPE_PROTECTED,
                                        NULL, issue_now, &resolved);

    st_malformed = geo_auth_check_context(session, GEO_AUTH_SCOPE_PROTECTED,
                                          "Basic dXNlcjpwYXNz", issue_now, &resolved);

    make_bearer_header(header, sizeof header,
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");
    st_unknown = geo_auth_check_context(session, GEO_AUTH_SCOPE_PROTECTED,
                                        header, issue_now, &resolved);

    uid.value = 1001;
    issue_token(uid, issue_now, token, sizeof token);
    make_bearer_header(header, sizeof header, token);
    st_expired = geo_auth_check_context(session, GEO_AUTH_SCOPE_PROTECTED,
                                        header, issue_now + ttl, &resolved);

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, st_missing);
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, st_malformed);
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, st_unknown);
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, st_expired);
    TEST_ASSERT_EQUAL(st_missing, st_malformed);
    TEST_ASSERT_EQUAL(st_malformed, st_unknown);
    TEST_ASSERT_EQUAL(st_unknown, st_expired);
}

/* -------------------------------------------------------- accettazione */

/* Un token valido (emesso da geo_session_issue, F08) risolve l'id canonico e
 * autorizza l'operazione (UC-16 positivo). Con lo stub di F09 fallisce
 * (Expected 0 Was 1: la guardia non autorizza mai): F10 implementa la delega a
 * geo_session_validate e la risoluzione dell'id. */
static void test_token_valido_autorizza_ed_inietta_id(void)
{
    char token[GEO_SESSION_TOKEN_BUF_LEN];
    char header[GEO_SESSION_TOKEN_BUF_LEN + sizeof("Bearer ")];
    geo_owner_id owner;
    geo_owner_id uid;
    time_t now = (time_t)1000000;

    uid.value = 1001;
    issue_token(uid, now, token, sizeof token);
    make_bearer_header(header, sizeof header, token);

    reset_operation();
    TEST_ASSERT_EQUAL(1, guarded_protected_call(header, now, &owner));
    TEST_ASSERT_EQUAL(1, operation_ran);
    /* owner è riempito da guarded_protected_call sopra (assert). clang-analyzer
     * non modella l'abort del macro TEST_ASSERT_EQUAL e percorre il path in cui
     * la guardia fallisce e owner.value resta non inizializzato: falso positivo. */
    TEST_ASSERT_EQUAL_UINT64(1001, owner.value); // NOLINT(clang-analyzer-core.CallAndMessage)
}

/* --------------------------------------------- bearer case-insensitive */

/* RFC 7235: i nomi di scheme sono case-insensitive. "bearer"/"BEARER" con lo
 * stesso token autorizzano come "Bearer". Con lo stub di F09 fallisce (la
 * guardia non autorizza mai): F10 implementa il confronto case-insensitive del
 * prefisso. */
static void test_schema_bearer_case_insensitive(void)
{
    char token[GEO_SESSION_TOKEN_BUF_LEN];
    char header[GEO_SESSION_TOKEN_BUF_LEN + sizeof("Bearer ")];
    geo_owner_id owner;
    geo_owner_id uid;
    time_t now = (time_t)1000000;

    uid.value = 1001;
    issue_token(uid, now, token, sizeof token);

    snprintf(header, sizeof header, "bearer %s", token);
    reset_operation();
    TEST_ASSERT_EQUAL(1, guarded_protected_call(header, now, &owner));
    TEST_ASSERT_EQUAL(1, operation_ran);

    snprintf(header, sizeof header, "BEARER %s", token);
    reset_operation();
    TEST_ASSERT_EQUAL(1, guarded_protected_call(header, now, &owner));
    TEST_ASSERT_EQUAL(1, operation_ran);
}

/* ------------------------------------------------------- scope anonimo */

/* Register/Login (E10) sono gli unici metodi anonimi: con GEO_AUTH_SCOPE_ANON
 * la guardia passa senza token, anche con un header irrilevante (il metodo è
 * pubblico per contratto A10/E10). Con lo stub di F09 fallisce (Expected 0 Was
 * 2): F10 implementa il pass-through ANON. */
static void test_scope_anon_raggiungibile_senza_token(void)
{
    geo_owner_id resolved;

    TEST_ASSERT_EQUAL(GEO_OK,
        geo_auth_check_context(session, GEO_AUTH_SCOPE_ANON,
                               NULL, (time_t)1000, &resolved));
    TEST_ASSERT_EQUAL(GEO_OK,
        geo_auth_check_context(session, GEO_AUTH_SCOPE_ANON,
                               "Bearer not-a-real-token", (time_t)1000, &resolved));
}

/* ---------------------------------------------------- rifiuti input NULL */

/* sess o out_user_id NULL: errore di programmazione, GEO_ERR_INVALID_ARG
 * (STANDARD-C.md §4). Guard: passa con lo stub (che rispetta i NULL). */
static void test_rifiuta_input_null(void)
{
    geo_owner_id resolved;
    const char *h = "Bearer 0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
        geo_auth_check_context(NULL, GEO_AUTH_SCOPE_PROTECTED, h, (time_t)1000, &resolved));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
        geo_auth_check_context(session, GEO_AUTH_SCOPE_PROTECTED, h, (time_t)1000, NULL));
}

/* ------------------------------------------------------------ runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_senza_token_rifiutato_senza_esecuzione);
    RUN_TEST(test_header_malformato_rifiutato);
    RUN_TEST(test_token_sconosciuto_rifiutato);
    RUN_TEST(test_token_scaduto_rifiutato);
    RUN_TEST(test_esito_uniforme_tutte_le_modalita);
    RUN_TEST(test_token_valido_autorizza_ed_inietta_id);
    RUN_TEST(test_schema_bearer_case_insensitive);
    RUN_TEST(test_scope_anon_raggiungibile_senza_token);
    RUN_TEST(test_rifiuta_input_null);
    return UNITY_END();
}
