/*
 * Suite del mapping punto su file (nodo D04, coppia RED di D05).
 *
 * Verifica il round-trip del punto (insert/get/update/delete con versione,
 * owner e coordinate) su un handle della porta repository da
 * geo_store_create(path) reale, cioè un file temporaneo, e la persistenza
 * attraverso la riapertura dello store sullo stesso percorso. È la prova che
 * il backend non è solo in memoria: un punto scritto deve essere ritrovato
 * dopo destroy + create sullo stesso file. Il fake in memoria di D03 non può
 * soddisfare i test di persistenza (ignora il path), quindi questa suite è
 * specifica del mapping su file e non è coperta dal contratto D02.
 *
 * Stato RED attuale: l'amalgamation SQLite non è ancora vendored in
 * third_party/sqlite (cartella vuota, A13/B02), quindi la suite si compila e
 * linka contro lo stub minimo del mapping (stub_store_sqlite.c, stesso target)
 * che restituisce GEO_ERR_NOT_FOUND per ogni operazione. Tutte le asserzioni
 * che esigono comportamento reale falliscono (RED); D05 implementa il mapping
 * SQLite vero (src/store/geo_store_sqlite.c) e lo aggancia al posto dello stub
 * per portare la suite a verde.
 *
 * Isolamento: ogni test genera un percorso temporaneo unico in setUp
 * (mkstemp), apre un backend fresco su quel file e lo chiude in tearDown,
 * rimuovendo il file. Nessuno stato condiviso, nessuna dipendenza
 * dall'ordine di esecuzione. I test di persistenza chiudono e riaprono lo
 * store sullo stesso percorso dentro il test.
 */

#include "unity.h"
#include "geo_store.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

void setUp(void);
void tearDown(void);

/* Backend aperto per il test corrente (handle di geo_store_create su file). */
static geo_store *store;
/* Percorso del file temporaneo dello store corrente. */
static char store_path[64];

void setUp(void)
{
    int fd;

    (void)snprintf(store_path, sizeof store_path, "/tmp/geo_store_d04_XXXXXX");
    fd = mkstemp(store_path);
    TEST_ASSERT_TRUE_MESSAGE(fd >= 0, "mkstemp fallito: nessun percorso temporaneo");
    (void)close(fd);

    store = geo_store_create(store_path);
    TEST_ASSERT_NOT_NULL(store);
}

void tearDown(void)
{
    /* I test di persistenza chiudono store dentro il test e lo riaprono sullo
     * stesso percorso: tearDown distrugge il handle corrente. Il guard sul
     * NULL copre il percorso di errore in cui geo_store_create fallisce. */
    if (store != NULL) {
        geo_store_destroy(store);
        store = NULL;
    }
    (void)unlink(store_path);
}

/* ---------------------------------------------------------------- helper */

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

/* ------------------------------------------------------------------ punti */

/* Round-trip su handle da file: insert (versione 1) e get che ritrova lo
 * stesso record (id, coordinate, owner) con la stessa versione. */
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

/* ----------------------------------------------------------- persistenza */

/* Un punto scritto su file è ritrovato dopo la chiusura e la riapertura dello
 * store sullo stesso percorso, con record e versione intatti. È la prova che
 * il backend persiste davvero: un backend solo in memoria la fallisce. */
static void test_point_persistenza_attraverso_riapertura(void)
{
    geo_point_record p;
    geo_point_record loaded;
    geo_store_version v1 = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 1.5, -2.5, 3.25);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &v1));
    TEST_ASSERT_EQUAL_UINT64(1, v1);

    /* chiude lo store e lo riapre sullo stesso file */
    geo_store_destroy(store);
    store = geo_store_create(store_path);
    TEST_ASSERT_NOT_NULL(store);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT64(7, loaded.id.value);
    TEST_ASSERT_EQUAL_DOUBLE(1.5, loaded.coords.x);
    TEST_ASSERT_EQUAL_DOUBLE(-2.5, loaded.coords.y);
    TEST_ASSERT_EQUAL_DOUBLE(3.25, loaded.coords.z);
    TEST_ASSERT_EQUAL_UINT64(42, loaded.owner.value);
    TEST_ASSERT_EQUAL_UINT64(1, vcur);
}

/* Anche la versione progredita e le coordinate aggiornate persistono: dopo
 * insert + update (versione 2) e riapertura, la get ritrova il nuovo record
 * con versione 2. */
static void test_point_persistenza_update_attraverso_riapertura(void)
{
    geo_point_record p;
    geo_point_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    make_point(&p, 8, 99, 0.0, 0.0, 0.0);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    loaded.coords.x = 100.5;
    loaded.coords.z = -0.25;
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_update(store, &loaded, vcur, &v2));
    TEST_ASSERT_EQUAL_UINT64(2, v2);

    geo_store_destroy(store);
    store = geo_store_create(store_path);
    TEST_ASSERT_NOT_NULL(store);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_DOUBLE(100.5, loaded.coords.x);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, loaded.coords.y);
    TEST_ASSERT_EQUAL_DOUBLE(-0.25, loaded.coords.z);
    TEST_ASSERT_EQUAL_UINT64(99, loaded.owner.value);
    TEST_ASSERT_EQUAL_UINT64(2, vcur);
}

/* ------------------------------------------------------------ runner */

int main(void)
{
    UNITY_BEGIN();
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
    RUN_TEST(test_point_persistenza_attraverso_riapertura);
    RUN_TEST(test_point_persistenza_update_attraverso_riapertura);
    return UNITY_END();
}
