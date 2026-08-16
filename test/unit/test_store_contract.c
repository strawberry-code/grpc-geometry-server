/*
 * Suite di contratto della porta repository (nodo D02, coppia RED di D03).
 *
 * Verifica il comportamento comune che OGNI implementazione della porta
 * geo_store.h deve rispettare, indipendentemente dal backend: il fake in
 * memoria (D03) oggi, il mapping SQLite (D14) più avanti. È la stessa suite
 * che A14 compila contro il mapping SQLite: per questo usa SOLO le firme della
 * porta e geo_store_create(NULL), mai dettagli del backend.
 *
 * Cosa copre (il contratto di geo_store.h):
 *  - utenti: round-trip insert + find_by_username + find_by_id, username
 *    duplicato -> GEO_ERR_CONFLICT, assente -> GEO_ERR_NOT_FOUND;
 *  - punti e figure: round-trip insert/get, id duplicato -> CONFLICT, get
 *    assente -> NOT_FOUND, update/delete con versione corrente ok e con
 *    versione stantia -> CONFLICT, mutazione su risorsa assente -> NOT_FOUND;
 *  - versioni: versione 1 all'insert, incremento a ogni update;
 *  - transazioni: begin/commit rende visibile, rollback annulla, e i percorsi
 *    di errore documentati (nidificazione rifiutata, commit/rollback senza
 *    transazione attiva).
 *
 * Stato RED attuale: la suite si compila e linka contro lo stub minimo
 * (stub_store.c, stesso target) che restituisce GEO_ERR_NOT_FOUND per ogni
 * operazione. Tutte le asserzioni che esigono comportamento reale falliscono;
 * D03 implementa il fake in memoria per portare la suite a verde, poi D14 la
 * ricompila identica contro SQLite.
 *
 * Isolamento: ogni test apre un backend fresco in setUp (geo_store_create(NULL))
 * e lo chiude in tearDown. Nessuno stato condiviso, nessuna dipendenza
 * dall'ordine di esecuzione.
 */

#include "unity.h"
#include "geo_store.h"

#include <stdint.h>
#include <stdio.h>

/* Stringa PHC di prova per password_hash (A10): campo opaco per la porta, il
 * test ne verifica solo il round-trip, non esegue la derivazione. */
#define PHC_TEST_HASH "pbkdf2-sha256$1000$c2FsdHNhbHQ$YWJjZGVmZ2hpamtsbW5vcA"

void setUp(void);
void tearDown(void);

/* Backend aperto per il test corrente (handle di geo_store_create(NULL)). */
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

static void make_user(geo_store_user *u, uint64_t id, const char *username)
{
    geo_store_user zeroed = {0};

    *u = zeroed;
    u->id.value = id;
    snprintf(u->username, sizeof u->username, "%s", username);
    snprintf(u->password_hash, sizeof u->password_hash, "%s", PHC_TEST_HASH);
}

static void make_point(geo_point_record *p, uint64_t id, uint64_t owner,
                       double x, double y, double z)
{
    geo_point_record zeroed = {0};

    *p = zeroed;
    p->id.value = id;
    p->coords.x = x;
    p->coords.y = y;
    p->coords.z = z;
    p->owner.value = owner;
}

static void make_figure(geo_figure_record *f, uint64_t id, uint64_t owner,
                        const char *label)
{
    geo_figure_record zeroed = {0};

    *f = zeroed;
    f->id.value = id;
    f->owner.value = owner;
    snprintf(f->label, sizeof f->label, "%s", label);
    f->face_count = 0;
}

/* ----------------------------------------------------------------- utenti */

/* Round-trip completo: insert, poi ritrovamento per username e per id, con
 * tutti i campi (id, username, password_hash) preservati. */
static void test_user_roundtrip(void)
{
    geo_store_user in;
    geo_store_user out;
    geo_status st;

    make_user(&in, 1001, "alice");

    st = geo_store_user_insert(store, &in, &out);
    TEST_ASSERT_EQUAL(GEO_OK, st);
    TEST_ASSERT_EQUAL_UINT64(1001, out.id.value);
    TEST_ASSERT_EQUAL_STRING("alice", out.username);
    TEST_ASSERT_EQUAL_STRING(PHC_TEST_HASH, out.password_hash);

    st = geo_store_user_find_by_username(store, "alice", &out);
    TEST_ASSERT_EQUAL(GEO_OK, st);
    TEST_ASSERT_EQUAL_UINT64(1001, out.id.value);
    TEST_ASSERT_EQUAL_STRING("alice", out.username);
    TEST_ASSERT_EQUAL_STRING(PHC_TEST_HASH, out.password_hash);

    st = geo_store_user_find_by_id(store, (geo_owner_id){ .value = 1001 }, &out);
    TEST_ASSERT_EQUAL(GEO_OK, st);
    TEST_ASSERT_EQUAL_UINT64(1001, out.id.value);
    TEST_ASSERT_EQUAL_STRING("alice", out.username);
    TEST_ASSERT_EQUAL_STRING(PHC_TEST_HASH, out.password_hash);
}

/* Lo username è univoco: un secondo insert con lo stesso username (id diverso)
 * produce CONFLICT (il layer auth lo mappa su ALREADY_EXISTS, A10/F06). */
static void test_user_insert_duplicato_conflitto(void)
{
    geo_store_user a;
    geo_store_user b;
    geo_store_user out;

    make_user(&a, 1001, "alice");
    make_user(&b, 1002, "alice");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_insert(store, &a, &out));
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT, geo_store_user_insert(store, &b, &out));
}

/* Utente assente: find per username e per id restituiscono NOT_FOUND. */
static void test_user_assente_not_found(void)
{
    geo_store_user out;

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_user_find_by_username(store, "nessuno", &out));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_user_find_by_id(store, (geo_owner_id){ .value = 9999 },
                                                &out));
}

/* Input NULL documentati dalla porta: user NULL e out NULL -> INVALID_ARG. */
static void test_user_insert_input_null(void)
{
    geo_store_user in;
    geo_store_user out;

    make_user(&in, 1001, "alice");

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_store_user_insert(store, NULL, &out));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_store_user_insert(store, &in, NULL));
}

/* ------------------------------------------------------------------ punti */

/* Round-trip: insert (versione 1) e get che ritrova lo stesso record con la
 * stessa versione. */
static void test_point_roundtrip(void)
{
    geo_point_record p;
    geo_point_record loaded;
    geo_store_version ver = 0;
    geo_store_version ver_loaded = 0;

    make_point(&p, 7, 42, 1.5, -2.5, 3.25);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &ver));
    TEST_ASSERT_EQUAL_UINT64(1, ver);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &ver_loaded));
    TEST_ASSERT_EQUAL_UINT64(7, loaded.id.value);
    TEST_ASSERT_EQUAL_DOUBLE(1.5, loaded.coords.x);
    TEST_ASSERT_EQUAL_DOUBLE(-2.5, loaded.coords.y);
    TEST_ASSERT_EQUAL_DOUBLE(3.25, loaded.coords.z);
    TEST_ASSERT_EQUAL_UINT64(42, loaded.owner.value);
    TEST_ASSERT_EQUAL_UINT64(1, ver_loaded);
}

/* Id duplicato all'insert: la seconda insert con lo stesso id -> CONFLICT. */
static void test_point_insert_duplicato_conflitto(void)
{
    geo_point_record p;
    geo_store_version ver = 0;

    make_point(&p, 7, 42, 1.0, 2.0, 3.0);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &ver));
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT, geo_store_point_insert(store, &p, &ver));
}

/* Get di un id mai inserito -> NOT_FOUND. */
static void test_point_get_assente_not_found(void)
{
    geo_point_record out;
    geo_store_version ver = 0;

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_point_get(store, (geo_point_id){ .value = 999 },
                                          &out, &ver));
}

/* Update con la versione corrente: ok, la versione incrementa e la modifica è
 * visibile alla get successiva. */
static void test_point_update_versione_ok(void)
{
    geo_point_record p;
    geo_point_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 0.0, 0.0, 0.0);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &v1));
    TEST_ASSERT_EQUAL_UINT64(1, v1);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT64(v1, vcur);

    loaded.coords.x = 9.5;
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_update(store, &loaded, vcur, &v2));
    TEST_ASSERT_EQUAL_UINT64(v1 + 1, v2);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_DOUBLE(9.5, loaded.coords.x);
    TEST_ASSERT_EQUAL_UINT64(v2, vcur);
}

/* Update con una versione stantia (il record è già andato avanti): CONFLICT,
 * il meccanismo di optimistic concurrency di D12/D13. */
static void test_point_update_versione_stantia_conflitto(void)
{
    geo_point_record p;
    geo_point_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 0.0, 0.0, 0.0);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_update(store, &loaded, vcur, &v2));

    /* ora la versione corrente è v2: riusare v1 come expected è obsoleto */
    loaded.coords.y = 1.0;
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT,
                      geo_store_point_update(store, &loaded, v1, &vcur));
}

/* Update su un punto inesistente -> NOT_FOUND. */
static void test_point_update_assente_not_found(void)
{
    geo_point_record p;
    geo_store_version ver = 0;

    make_point(&p, 999, 42, 0.0, 0.0, 0.0);

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_point_update(store, &p, 1, &ver));
}

/* Delete con la versione corrente: ok, e la get successiva -> NOT_FOUND. */
static void test_point_delete_versione_ok(void)
{
    geo_point_record p;
    geo_point_record loaded;
    geo_store_version v1 = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 1.0, 1.0, 1.0);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_delete(store, p.id, vcur));

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_point_get(store, p.id, &loaded, &vcur));
}

/* Delete con versione stantia -> CONFLICT. */
static void test_point_delete_versione_stantia_conflitto(void)
{
    geo_point_record p;
    geo_point_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 1.0, 1.0, 1.0);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_update(store, &loaded, vcur, &v2));

    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT, geo_store_point_delete(store, p.id, v1));
}

/* Delete su un punto inesistente -> NOT_FOUND. */
static void test_point_delete_assente_not_found(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_point_delete(store, (geo_point_id){ .value = 999 }, 1));
}

/* Input NULL documentati dalla porta: point NULL e out_version NULL ->
 * INVALID_ARG. */
static void test_point_insert_input_null(void)
{
    geo_point_record p;
    geo_store_version ver = 0;

    make_point(&p, 7, 42, 1.0, 2.0, 3.0);

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_store_point_insert(store, NULL, &ver));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_store_point_insert(store, &p, NULL));
}

/* ---------------------------------------------------------------- figure */

/* Round-trip: insert (versione 1) e get che ritrova lo stesso record (id,
 * label, owner, facce vuote) con la stessa versione. */
static void test_figure_roundtrip(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version ver = 0;
    geo_store_version ver_loaded = 0;

    make_figure(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL_UINT64(1, ver);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &ver_loaded));
    TEST_ASSERT_EQUAL_UINT64(3, loaded.id.value);
    TEST_ASSERT_EQUAL_STRING("cubo", loaded.label);
    TEST_ASSERT_EQUAL_UINT64(42, loaded.owner.value);
    TEST_ASSERT_EQUAL_UINT64(0, (uint64_t)loaded.face_count);
    TEST_ASSERT_EQUAL_UINT64(1, ver_loaded);
}

/* Id duplicato all'insert della figura -> CONFLICT. */
static void test_figure_insert_duplicato_conflitto(void)
{
    geo_figure_record f;
    geo_store_version ver = 0;

    make_figure(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT, geo_store_figure_insert(store, &f, &ver));
}

/* Get di una figura mai inserita -> NOT_FOUND. */
static void test_figure_get_assente_not_found(void)
{
    geo_figure_record out;
    geo_store_version ver = 0;

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_figure_get(store, (geo_figure_id){ .value = 999 },
                                           &out, &ver));
}

/* Update con la versione corrente: ok, la versione incrementa e la nuova label
 * è visibile alla get successiva. */
static void test_figure_update_versione_ok(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    make_figure(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT64(v1, vcur);

    snprintf(loaded.label, sizeof loaded.label, "%s", "tetraedro");
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_update(store, &loaded, vcur, &v2));
    TEST_ASSERT_EQUAL_UINT64(v1 + 1, v2);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_STRING("tetraedro", loaded.label);
    TEST_ASSERT_EQUAL_UINT64(v2, vcur);
}

/* Update con versione stantia -> CONFLICT. */
static void test_figure_update_versione_stantia_conflitto(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    make_figure(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_update(store, &loaded, vcur, &v2));

    snprintf(loaded.label, sizeof loaded.label, "%s", "tetraedro");
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT,
                      geo_store_figure_update(store, &loaded, v1, &vcur));
}

/* Update su una figura inesistente -> NOT_FOUND. */
static void test_figure_update_assente_not_found(void)
{
    geo_figure_record f;
    geo_store_version ver = 0;

    make_figure(&f, 999, 42, "fantasma");

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_figure_update(store, &f, 1, &ver));
}

/* Delete con la versione corrente: ok, e la get successiva -> NOT_FOUND. */
static void test_figure_delete_versione_ok(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version v1 = 0;
    geo_store_version vcur = 0;

    make_figure(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_delete(store, f.id, vcur));

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_figure_get(store, f.id, &loaded, &vcur));
}

/* Delete con versione stantia -> CONFLICT. */
static void test_figure_delete_versione_stantia_conflitto(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    make_figure(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_update(store, &loaded, vcur, &v2));

    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT, geo_store_figure_delete(store, f.id, v1));
}

/* Delete su una figura inesistente -> NOT_FOUND. */
static void test_figure_delete_assente_not_found(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_figure_delete(store, (geo_figure_id){ .value = 999 }, 1));
}

/* Input NULL documentati dalla porta: figure NULL e out_version NULL ->
 * INVALID_ARG. */
static void test_figure_insert_input_null(void)
{
    geo_figure_record f;
    geo_store_version ver = 0;

    make_figure(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_store_figure_insert(store, NULL, &ver));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_store_figure_insert(store, &f, NULL));
}

/* ---------------------------------------------------------- transazioni */

/* begin + insert + commit: dopo il commit la risorsa è visibile alle letture
 * successive. */
static void test_tx_commit_rende_visibile(void)
{
    geo_store_user in;
    geo_store_user out;

    make_user(&in, 1001, "alice");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_insert(store, &in, &out));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_commit(store));

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_find_by_username(store, "alice", &out));
    TEST_ASSERT_EQUAL_UINT64(1001, out.id.value);
}

/* begin + insert + rollback: dopo il rollback nessuna mutazione del gruppo è
 * persistita, la lettura -> NOT_FOUND. */
static void test_tx_rollback_annulla(void)
{
    geo_store_user in;
    geo_store_user out;

    make_user(&in, 1001, "alice");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_insert(store, &in, &out));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_rollback(store));

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_user_find_by_username(store, "alice", &out));
}

/* Il rollback annulla solo la transazione corrente: ciò che era già stato
 * committato prima resta visibile. */
static void test_tx_rollback_preserva_stato_precedente(void)
{
    geo_store_user alice;
    geo_store_user bob;
    geo_store_user out;

    make_user(&alice, 1001, "alice");
    make_user(&bob, 1002, "bob");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_insert(store, &alice, &out));

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_insert(store, &bob, &out));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_rollback(store));

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_find_by_username(store, "alice", &out));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_user_find_by_username(store, "bob", &out));
}

/* Niente nidificazione nel MVP: un secondo begin a transazione attiva ->
 * INVALID_ARG. */
static void test_tx_begin_nidificato_rifiutato(void)
{
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_store_tx_begin(store));
    /* chiude la transazione per lasciare il backend pulito per il tearDown */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_rollback(store));
}

/* Commit senza transazione attiva -> INVALID_ARG. */
static void test_tx_commit_senza_begin_rifiutato(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_store_tx_commit(store));
}

/* Rollback senza transazione attiva -> INVALID_ARG. */
static void test_tx_rollback_senza_begin_rifiutato(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_store_tx_rollback(store));
}

/* ------------------------------------------------------------ runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_user_roundtrip);
    RUN_TEST(test_user_insert_duplicato_conflitto);
    RUN_TEST(test_user_assente_not_found);
    RUN_TEST(test_user_insert_input_null);
    RUN_TEST(test_point_roundtrip);
    RUN_TEST(test_point_insert_duplicato_conflitto);
    RUN_TEST(test_point_get_assente_not_found);
    RUN_TEST(test_point_update_versione_ok);
    RUN_TEST(test_point_update_versione_stantia_conflitto);
    RUN_TEST(test_point_update_assente_not_found);
    RUN_TEST(test_point_delete_versione_ok);
    RUN_TEST(test_point_delete_versione_stantia_conflitto);
    RUN_TEST(test_point_delete_assente_not_found);
    RUN_TEST(test_point_insert_input_null);
    RUN_TEST(test_figure_roundtrip);
    RUN_TEST(test_figure_insert_duplicato_conflitto);
    RUN_TEST(test_figure_get_assente_not_found);
    RUN_TEST(test_figure_update_versione_ok);
    RUN_TEST(test_figure_update_versione_stantia_conflitto);
    RUN_TEST(test_figure_update_assente_not_found);
    RUN_TEST(test_figure_delete_versione_ok);
    RUN_TEST(test_figure_delete_versione_stantia_conflitto);
    RUN_TEST(test_figure_delete_assente_not_found);
    RUN_TEST(test_figure_insert_input_null);
    RUN_TEST(test_tx_commit_rende_visibile);
    RUN_TEST(test_tx_rollback_annulla);
    RUN_TEST(test_tx_rollback_preserva_stato_precedente);
    RUN_TEST(test_tx_begin_nidificato_rifiutato);
    RUN_TEST(test_tx_commit_senza_begin_rifiutato);
    RUN_TEST(test_tx_rollback_senza_begin_rifiutato);
    return UNITY_END();
}
