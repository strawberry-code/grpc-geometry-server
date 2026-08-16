/*
 * Suite del mapping figura su file (nodo D06, coppia RED di D07).
 *
 * Verifica il round-trip della figura (insert/get/update/delete con versione,
 * label, owner, facce orientate che referenziano punti, colori di figura e di
 * faccia) su un handle della porta repository da geo_store_create(path) reale,
 * cioè un file temporaneo, e la persistenza attraverso la riapertura dello
 * store sullo stesso percorso. È la controparte figura della suite D04
 * (test_store_point_sqlite.c) e la prova che il mapping SQLite persiste la
 * figura completa, non solo i metadati.
 *
 * Cosa copre (record geo_figure_record di geo_figures.h, decisioni A03/A04/A08/A09):
 *  - round-trip insert/get di una figura con soli metadati (label, owner);
 *  - round-trip insert/get di una figura completa: owner, label, colore di
 *    figura (A08, UC-14), facce orientate i cui vertex_ids referenziano punti
 *    inseriti (A03/A04) e override di colore per faccia (A08, UC-15) che
 *    convive col default di figura;
 *  - versione e optimistic concurrency (D12/D13): insert versione 1, update che
 *    incrementa, update/delete con versione stantia -> CONFLICT;
 *  - percorsi di errore del contratto: id duplicato -> CONFLICT, risorsa
 *    assente -> NOT_FOUND, input NULL -> INVALID_ARG;
 *  - delete di una figura con facce e ri-insert dello stesso id: la rimozione
 *    deve essere atomica anche sulle facce, altrimenti il ri-insert confligge o
 *    lascia orfani (guarda la scelta di schema di D07);
 *  - persistenza attraverso la riapertura dello store sullo stesso file, con
 *    record completo (facce, colori) e versione intatti.
 *
 * Stato RED attuale: il mapping SQLite (src/store/geo_store_sqlite.c) è stato
 * implementato da D05 solo per i PUNTI; le firme figura restano stub che
 * restituiscono GEO_ERR_NOT_FOUND dopo la validazione al confine (geo_store.h,
 * "fuori scope del nodo D05"). Le asserzioni che esigono comportamento reale
 * (insert che restituisce GEO_OK e versione 1, get che ritrova il record,
 * update/delete che hanno successo) falliscono per asserzione: è la ragione
 * giusta. Le asserzioni su NOT_FOUND/INVALID_ARG passano già perché lo stub le
 * rispetta per costruzione, ma restano nel contratto per sorvegliare D07.
 *
 * Punto di aggancio per D07: implementare in geo_store_sqlite.c le quattro
 * firme figura (geo_store_figure_insert/get/update/delete) con lo stesso stile
 * del mapping punto (prepared statement, versione monotona, mapping degli
 * errori SQLite -> geo_status), più lo schema e gli statement per persistere
 * le facce (fino a GEO_FACES_PER_FIGURE_MAX facce, fino a GEO_FACE_VERTEX_MAX
 * vertici per faccia, vertex_ids come riferimenti a id di punti) e i colori di
 * figura e di faccia. Il delete deve rimuovere anche le facce (atomicità del
 * record). Questa suite è la definizione di fatto del comportamento atteso.
 *
 * Isolamento: ogni test genera un percorso temporaneo unico in setUp
 * (mkstemp), apre un backend fresco su quel file e lo chiude in tearDown,
 * rimuovendo il file. Nessuno stato condiviso, nessuna dipendenza
 * dall'ordine di esecuzione. I test di persistenza chiudono e riaprono lo
 * store sullo stesso percorso dentro il test. Il fake in memoria (D03) ignora
 * il path, quindi questa suite è specifica del mapping su file e non è coperta
 * da contract_store.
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

    (void)snprintf(store_path, sizeof store_path, "/tmp/geo_store_d06_XXXXXX");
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

static void make_figure(geo_figure_record *f, uint64_t id, uint64_t owner,
                        const char *label)
{
    geo_figure_record zeroed = {0};

    *f = zeroed;
    f->id.value = id;
    f->owner.value = owner;
    (void)snprintf(f->label, sizeof f->label, "%s", label);
}

/* Figura completa (A03/A08): label, owner, colore di figura, due facce, la
 * prima con override di colore e la seconda senza (usa il default di figura).
 * I vertex_ids referenziano i punti 1..7 inseriti da insert_referenced_points. */
static void build_figure_full(geo_figure_record *f, uint64_t id)
{
    geo_figure_record zeroed = {0};
    geo_face *face;

    *f = zeroed;
    f->id.value = id;
    f->owner.value = 42;
    (void)snprintf(f->label, sizeof f->label, "%s", "cubo");
    f->has_color = true;
    f->color.r = 0x10;
    f->color.g = 0x20;
    f->color.b = 0x30;

    face = &f->faces[f->face_count];
    face->vertex_count = 3;
    face->vertex_ids[0].value = 1;
    face->vertex_ids[1].value = 2;
    face->vertex_ids[2].value = 3;
    face->has_color = true; /* override di faccia (A08, UC-15) */
    face->color.r = 0xaa;
    face->color.g = 0xbb;
    face->color.b = 0xcc;
    ++f->face_count;

    face = &f->faces[f->face_count];
    face->vertex_count = 4;
    face->vertex_ids[0].value = 4;
    face->vertex_ids[1].value = 5;
    face->vertex_ids[2].value = 6;
    face->vertex_ids[3].value = 7;
    face->has_color = false; /* default di figura */
    ++f->face_count;
}

/* Inserta i punti 1..7 referenziati dalle facce di build_figure_full. Il
 * mapping punto è già implementato (D05): questa è la premessa realistica per
 * facce i cui vertex_ids puntano a punti esistenti dello stesso owner (A09). */
static void insert_referenced_points(void)
{
    geo_point_record p;
    geo_store_version ver = 0;
    uint64_t i;

    for (i = 1; i <= 7; ++i) {
        make_point(&p, i, 42, (double)i, 0.0, 0.0);
        TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &ver));
    }
}

/* Verifica che il record letto sia la figura completa costruita da
 * build_figure_full(&f, 3): metadati, colori di figura, facce con vertex_ids e
 * override di colore. È la prova che il round-trip preserva ogni campo. */
static void assert_figure_full_equal(const geo_figure_record *got)
{
    TEST_ASSERT_EQUAL_UINT64(3, got->id.value);
    TEST_ASSERT_EQUAL_STRING("cubo", got->label);
    TEST_ASSERT_EQUAL_UINT64(42, got->owner.value);
    TEST_ASSERT_TRUE(got->has_color);
    TEST_ASSERT_EQUAL_UINT8(0x10, got->color.r);
    TEST_ASSERT_EQUAL_UINT8(0x20, got->color.g);
    TEST_ASSERT_EQUAL_UINT8(0x30, got->color.b);

    TEST_ASSERT_EQUAL_UINT64(2, (uint64_t)got->face_count);

    TEST_ASSERT_EQUAL_UINT64(3, (uint64_t)got->faces[0].vertex_count);
    TEST_ASSERT_EQUAL_UINT64(1, got->faces[0].vertex_ids[0].value);
    TEST_ASSERT_EQUAL_UINT64(2, got->faces[0].vertex_ids[1].value);
    TEST_ASSERT_EQUAL_UINT64(3, got->faces[0].vertex_ids[2].value);
    TEST_ASSERT_TRUE(got->faces[0].has_color);
    TEST_ASSERT_EQUAL_UINT8(0xaa, got->faces[0].color.r);
    TEST_ASSERT_EQUAL_UINT8(0xbb, got->faces[0].color.g);
    TEST_ASSERT_EQUAL_UINT8(0xcc, got->faces[0].color.b);

    TEST_ASSERT_EQUAL_UINT64(4, (uint64_t)got->faces[1].vertex_count);
    TEST_ASSERT_EQUAL_UINT64(4, got->faces[1].vertex_ids[0].value);
    TEST_ASSERT_EQUAL_UINT64(5, got->faces[1].vertex_ids[1].value);
    TEST_ASSERT_EQUAL_UINT64(6, got->faces[1].vertex_ids[2].value);
    TEST_ASSERT_EQUAL_UINT64(7, got->faces[1].vertex_ids[3].value);
    TEST_ASSERT_FALSE(got->faces[1].has_color);
}

/* ---------------------------------------------------------------- figure */

/* Round-trip dei metadati: insert (versione 1) e get che ritrova lo stesso
 * record (id, label, owner, nessun colore, nessuna faccia). */
static void test_figure_roundtrip_metadati(void)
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
    TEST_ASSERT_FALSE(loaded.has_color);
    TEST_ASSERT_EQUAL_UINT64(0, (uint64_t)loaded.face_count);
    TEST_ASSERT_EQUAL_UINT64(1, ver_loaded);
}

/* Round-trip del record completo: figura con colore e due facce i cui
 * vertex_ids referenziano punti inseriti. La get deve ritrovare ogni campo,
 * incluso l'override di colore della prima faccia. */
static void test_figure_roundtrip_facce_e_colori(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version ver = 0;
    geo_store_version ver_loaded = 0;

    insert_referenced_points();
    build_figure_full(&f, 3);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL_UINT64(1, ver);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &ver_loaded));
    assert_figure_full_equal(&loaded);
    TEST_ASSERT_EQUAL_UINT64(1, ver_loaded);
}

/* Id duplicato all'insert: la seconda insert con lo stesso id -> CONFLICT. */
static void test_figure_insert_duplicato_conflitto(void)
{
    geo_figure_record f;
    geo_store_version ver = 0;

    make_figure(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT, geo_store_figure_insert(store, &f, &ver));
}

/* Get di un id mai inserito -> NOT_FOUND. */
static void test_figure_get_assente_not_found(void)
{
    geo_figure_record out;
    geo_store_version ver = 0;

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_figure_get(store, (geo_figure_id){ .value = 999 },
                                           &out, &ver));
}

/* Update con la versione corrente: ok, la versione incrementa e la modifica
 * (label, colore di figura, terza faccia aggiunta) è visibile alla get
 * successiva. È il percorso di "aggiunta faccia" (C12) e "colori" (C20) a
 * livello di porta. */
static void test_figure_update_versione_ok(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_face *face;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    insert_referenced_points();
    build_figure_full(&f, 3);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));
    TEST_ASSERT_EQUAL_UINT64(1, v1);
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT64(v1, vcur);

    (void)snprintf(loaded.label, sizeof loaded.label, "%s", "tetraedro");
    loaded.color.r = 0x01;
    face = &loaded.faces[loaded.face_count];
    face->vertex_count = 3;
    face->vertex_ids[0].value = 1;
    face->vertex_ids[1].value = 4;
    face->vertex_ids[2].value = 7;
    ++loaded.face_count;

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_update(store, &loaded, vcur, &v2));
    TEST_ASSERT_EQUAL_UINT64(v1 + 1, v2);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_STRING("tetraedro", loaded.label);
    TEST_ASSERT_EQUAL_UINT8(0x01, loaded.color.r);
    TEST_ASSERT_EQUAL_UINT64(3, (uint64_t)loaded.face_count);
    TEST_ASSERT_EQUAL_UINT64(v2, vcur);
}

/* Update con una versione stantia (il record è già andato avanti): CONFLICT,
 * il meccanismo di optimistic concurrency di D12/D13. */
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

    /* ora la versione corrente è v2: riusare v1 come expected è obsoleto */
    (void)snprintf(loaded.label, sizeof loaded.label, "%s", "tetraedro");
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

/* Delete con la versione corrente: ok, la get successiva -> NOT_FOUND, e il
 * ri-insert dello stesso id funziona: il delete deve aver rimosso anche le
 * facce (atomicità del record), altrimenti il ri-insert confligge o lascia
 * orfani che la get successiva ritroverebbe. */
static void test_figure_delete_versione_ok(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version v1 = 0;
    geo_store_version vcur = 0;

    insert_referenced_points();
    build_figure_full(&f, 3);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_delete(store, f.id, vcur));

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_figure_get(store, f.id, &loaded, &vcur));

    /* ri-insert dello stesso id: la figura e le sue facce devono essere sparite */
    build_figure_full(&f, 3);
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));
    TEST_ASSERT_EQUAL_UINT64(1, v1);
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    assert_figure_full_equal(&loaded);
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

/* ----------------------------------------------------------- persistenza */

/* Una figura completa scritta su file è ritrovata dopo la chiusura e la
 * riapertura dello store sullo stesso percorso, con record (metadati, facce,
 * colori) e versione intatti, e i punti referenziati dalle facce ancora
 * presenti. È la prova che il mapping persiste davvero l'intero record. */
static void test_figure_persistenza_attraverso_riapertura(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_point_record p;
    geo_store_version v1 = 0;
    geo_store_version vcur = 0;

    insert_referenced_points();
    build_figure_full(&f, 3);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));
    TEST_ASSERT_EQUAL_UINT64(1, v1);

    /* chiude lo store e lo riapre sullo stesso file */
    geo_store_destroy(store);
    store = geo_store_create(store_path);
    TEST_ASSERT_NOT_NULL(store);

    /* il punto referenziato dalla faccia è ancora lì (persistenza punto, D05) */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, (geo_point_id){ .value = 1 },
                                                  &p, &vcur));

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    assert_figure_full_equal(&loaded);
    TEST_ASSERT_EQUAL_UINT64(1, vcur);
}

/* Anche la versione progredita e le modifiche persistono: dopo insert + update
 * (versione 2, label cambiata) e riapertura, la get ritrova il nuovo record
 * con versione 2. */
static void test_figure_persistenza_update_attraverso_riapertura(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    insert_referenced_points();
    build_figure_full(&f, 4);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    (void)snprintf(loaded.label, sizeof loaded.label, "%s", "tetraedro");
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_update(store, &loaded, vcur, &v2));
    TEST_ASSERT_EQUAL_UINT64(2, v2);

    geo_store_destroy(store);
    store = geo_store_create(store_path);
    TEST_ASSERT_NOT_NULL(store);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_STRING("tetraedro", loaded.label);
    TEST_ASSERT_EQUAL_UINT64(2, (uint64_t)loaded.face_count);
    TEST_ASSERT_EQUAL_UINT64(2, vcur);
}

/* ------------------------------------------------------------ runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_figure_roundtrip_metadati);
    RUN_TEST(test_figure_roundtrip_facce_e_colori);
    RUN_TEST(test_figure_insert_duplicato_conflitto);
    RUN_TEST(test_figure_get_assente_not_found);
    RUN_TEST(test_figure_update_versione_ok);
    RUN_TEST(test_figure_update_versione_stantia_conflitto);
    RUN_TEST(test_figure_update_assente_not_found);
    RUN_TEST(test_figure_delete_versione_ok);
    RUN_TEST(test_figure_delete_versione_stantia_conflitto);
    RUN_TEST(test_figure_delete_assente_not_found);
    RUN_TEST(test_figure_insert_input_null);
    RUN_TEST(test_figure_persistenza_attraverso_riapertura);
    RUN_TEST(test_figure_persistenza_update_attraverso_riapertura);
    return UNITY_END();
}
