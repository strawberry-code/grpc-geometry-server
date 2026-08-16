/*
 * Suite delle transazioni della porta repository su SQLite (nodo D10, coppia
 * RED di D11).
 *
 * Verifica il contratto delle transazioni di geo_store.h (begin/commit/rollback,
 * niente nidificazione, rifiuto di commit/rollback senza transazione attiva,
 * A07 INVALID_ARG) e l'atomicità della scrittura: una scrittura parziale o
 * fallita non deve mai lasciare una figura persistita a metà. È la coppia RED
 * di D11, che implementa (o conferma) le transazioni nella variante SQLite.
 *
 * Cosa copre:
 *  - il contratto base: begin -> mutazioni -> commit rende visibile; begin ->
 *    mutazioni -> rollback annulla; il rollback ripristina lo stato pre-begin;
 *    il rollback dopo un commit non tocca lo stato committato;
 *  - i percorsi di errore documentati: begin nidificato, commit e rollback
 *    senza transazione attiva -> GEO_ERR_INVALID_ARG (A07);
 *  - l'atomicità del record figura+facce (D10): il rollback di una transazione
 *    che ha inserito una figura con facce non lascia né la riga figures né le
 *    righe faces, né nella vista della transazione né su disco attraverso la
 *    riapertura dello store (prova: lo stesso id è di nuovo inseribile con le
 *    stesse facce, un residuo avrebbe violato la PRIMARY KEY -> CONFLICT);
 *  - l'atomicità su mutazione fallita: una scrittura che fallisce (id duplicato
 *    o versione stantia) non lascia stato a metà dentro la transazione, la
 *    transazione resta viva e il rollback successivo annulla l'intero gruppo.
 *
 * Scelta del backend: la suite si compila contro il mapping SQLite vero
 * (geo::store_sqlite, A14), il target del nodo D11. Il fake in memoria (D03)
 * ha già la copertura delle transazioni nel contratto contract_store (D02),
 * quindi non viene duplicato qui; il file usa SOLO le firme di geo_store.h e
 * geo_store_create(NULL), quindi è riportabile al fake se D14 lo richiede.
 *
 * Stato: il mapping SQLite ha già le transazioni native BEGIN/COMMIT/ROLLBACK
 * (D05/D07), quindi la suite nasce GREEN. La prova di non-vacuità (Jidoka) e il
 * residuo per D11 sono descritti nel ticket D10.
 *
 * Isolamento: setUp apre un backend SQLite in memoria (geo_store_create(NULL)),
 * tearDown lo chiude. L'unico test che tocca un file (persistenza del rollback)
 * crea e rimuove il proprio percorso temporaneo. Nessuno stato condiviso,
 * nessuna dipendenza dall'ordine di esecuzione.
 */

#include "unity.h"
#include "geo_store.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void setUp(void);
void tearDown(void);

/* Backend aperto per il test corrente (SQLite in memoria). */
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

static void make_figure_empty(geo_figure_record *f, uint64_t id, uint64_t owner,
                              const char *label)
{
    geo_figure_record zeroed = {0};

    *f = zeroed;
    f->id.value = id;
    f->owner.value = owner;
    snprintf(f->label, sizeof f->label, "%s", label);
    f->face_count = 0;
}

/* Figura con due facce (quads orientati, A03): 2 facce, 4 vertici ciascuna,
 * vertex_ids nell'ordine che preserva l'orientamento. La porta non valida i
 * riferimenti ai punti (A04: è responsabilità del dominio), quindi gli id
 * vertice sono scelti qui a caso. */
static void make_figure_two_faces(geo_figure_record *f, uint64_t id, uint64_t owner,
                                  const char *label)
{
    static const uint64_t ids[2][4] = {
        { 10, 11, 12, 13 },
        { 14, 15, 16, 17 },
    };
    size_t i;
    size_t j;

    make_figure_empty(f, id, owner, label);
    f->face_count = 2;
    for (i = 0; i < 2; ++i) {
        geo_face *face = &f->faces[i];

        face->vertex_count = 4;
        for (j = 0; j < 4; ++j) {
            face->vertex_ids[j].value = ids[i][j];
        }
        face->has_color = false;
    }
}

/* ---------------------------------------------------------- contratto tx */

/* begin -> insert punto e figura -> commit: dopo il commit le risorse sono
 * visibili alle letture successive (punto e figura con le facce). */
static void test_tx_commit_rende_visibili_le_mutazioni(void)
{
    geo_point_record p;
    geo_point_record loaded;
    geo_figure_record f;
    geo_figure_record floaded;
    geo_store_version ver = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 1.0, 2.0, 3.0);
    make_figure_two_faces(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &ver));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_commit(store));

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_DOUBLE(1.0, loaded.coords.x);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &floaded, &vcur));
    TEST_ASSERT_EQUAL_STRING("cubo", floaded.label);
    TEST_ASSERT_EQUAL_UINT64(2, (uint64_t)floaded.face_count);
}

/* begin -> insert punto e figura -> rollback: nessuna mutazione del gruppo è
 * persistita, entrambe le risorse restano assenti. */
static void test_tx_rollback_annulla_le_mutazioni(void)
{
    geo_point_record p;
    geo_figure_record f;
    geo_point_record ploaded;
    geo_figure_record floaded;
    geo_store_version ver = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 1.0, 2.0, 3.0);
    make_figure_two_faces(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &ver));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_rollback(store));

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_point_get(store, p.id, &ploaded, &vcur));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_figure_get(store, f.id, &floaded, &vcur));
}

/* Il rollback annulla solo la transazione corrente: ciò che esisteva prima del
 * begin (inclusa la versione di un update) torna esattamente com'era. */
static void test_tx_rollback_ripristina_stato_pre_begin(void)
{
    geo_point_record p1;
    geo_point_record p2;
    geo_point_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    make_point(&p1, 1, 42, 1.0, 1.0, 1.0);
    make_point(&p2, 2, 42, 2.0, 2.0, 2.0);
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p1, &v1));

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p1.id, &loaded, &vcur));
    loaded.coords.x = 99.0;
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_update(store, &loaded, vcur, &v2));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p2, &v2));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_rollback(store));

    /* p1 è tornato allo stato pre-begin: coordinate originali, versione 1 */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p1.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_DOUBLE(1.0, loaded.coords.x);
    TEST_ASSERT_EQUAL_UINT64(1, vcur);
    /* p2, nato dentro la transazione, non esiste più */
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_point_get(store, p2.id, &loaded, &vcur));
}

/* Un rollback dopo un commit non tocca lo stato già committato: la seconda
 * transazione (cancellazione poi annullata) ripristina ciò che era al suo
 * inizio, cioè il punto committato. */
static void test_tx_rollback_dopo_commit_non_tocca_stato_committato(void)
{
    geo_point_record p;
    geo_point_record loaded;
    geo_store_version ver = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 1.0, 2.0, 3.0);
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &ver));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_commit(store));

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_delete(store, p.id, vcur));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_rollback(store));

    /* il punto committato nella prima transazione è intatto */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT64(7, loaded.id.value);
}

/* Niente nidificazione nel MVP: un secondo begin a transazione attiva ->
 * INVALID_ARG (A07). */
static void test_tx_begin_nidificato_rifiutato(void)
{
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_store_tx_begin(store));
    /* chiude la transazione per lasciare il backend pulito per il tearDown */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_rollback(store));
}

/* Commit senza transazione attiva -> INVALID_ARG (A07). */
static void test_tx_commit_senza_begin_rifiutato(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_store_tx_commit(store));
}

/* Rollback senza transazione attiva -> INVALID_ARG (A07). */
static void test_tx_rollback_senza_begin_rifiutato(void)
{
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, geo_store_tx_rollback(store));
}

/* --------------------------------------------- atomicità (nodo D10) */

/* Cuore di D10: il rollback di una transazione che ha inserito una figura con
 * facce non lascia la figura persistita a metà. Nessuna riga figures né righe
 * faces superstite: la prova è che lo stesso id è di nuovo inseribile con le
 * stesse facce (una riga residua avrebbe violato la PRIMARY KEY di figures.id o
 * di faces(figure_id, face_index) -> CONFLICT). */
static void test_tx_rollback_figura_con_facce_atomico(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version ver = 0;
    geo_store_version vcur = 0;

    make_figure_two_faces(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_rollback(store));

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_figure_get(store, f.id, &loaded, &vcur));

    /* nessun residuo né su figures né su faces: re-insert con lo stesso id */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT64(2, (uint64_t)loaded.face_count);
}

/* Il commit di una figura con facce rende visibile il record completo (metadati
 * e facce nell'ordine e nell'orientamento scritti), con versione 1. */
static void test_tx_commit_figura_con_facce_completo(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version ver = 0;
    geo_store_version vcur = 0;

    make_figure_two_faces(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_commit(store));

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_STRING("cubo", loaded.label);
    TEST_ASSERT_EQUAL_UINT64(2, (uint64_t)loaded.face_count);
    TEST_ASSERT_EQUAL_UINT64(10, loaded.faces[0].vertex_ids[0].value);
    TEST_ASSERT_EQUAL_UINT64(13, loaded.faces[0].vertex_ids[3].value);
    TEST_ASSERT_EQUAL_UINT64(17, loaded.faces[1].vertex_ids[3].value);
    TEST_ASSERT_EQUAL_UINT64(1, vcur);
}

/* Una mutazione che fallisce dentro una transazione (id duplicato -> CONFLICT)
 * non lascia stato a metà: la scrittura è rifiutata, la transazione resta viva
 * (una mutazione successiva riesce) e il rollback annulla l'intero gruppo,
 * comprese le mutazioni riuscite prima della fallita. */
static void test_mutazione_fallita_in_tx_rollback_atomico(void)
{
    geo_point_record p;
    geo_figure_record f;
    geo_point_record ploaded;
    geo_figure_record floaded;
    geo_store_version ver = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 1.0, 2.0, 3.0);
    make_figure_two_faces(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &ver));
    /* id duplicato: la scrittura fallisce senza lasciare nulla */
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT, geo_store_point_insert(store, &p, &ver));
    /* la transazione è ancora attiva: un'altra mutazione riesce */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_rollback(store));

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_point_get(store, p.id, &ploaded, &vcur));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_figure_get(store, f.id, &floaded, &vcur));
}

/* Un update con versione stantia dentro una transazione -> CONFLICT e non
 * cambia lo stato corrente (il punto resta alla versione già aggiornata); il
 * rollback successivo annulla tutto il gruppo. */
static void test_update_versione_stantia_in_tx_atomico(void)
{
    geo_point_record p;
    geo_point_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 0.0, 0.0, 0.0);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    loaded.coords.x = 9.5;
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_update(store, &loaded, vcur, &v2));
    TEST_ASSERT_EQUAL_UINT64(2, v2);

    /* update con la versione iniziale (stantia): CONFLICT, nessuna modifica */
    loaded.coords.y = 1.0;
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT,
                      geo_store_point_update(store, &loaded, v1, &vcur));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_DOUBLE(9.5, loaded.coords.x);
    TEST_ASSERT_EQUAL_UINT64(2, vcur);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_rollback(store));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_point_get(store, p.id, &loaded, &vcur));
}

/* Un delete con versione stantia di una figura con facce, dentro una
 * transazione -> CONFLICT e la figura resta intera (riga figures + facce);
 * il rollback successivo annulla tutto il gruppo. */
static void test_delete_versione_stantia_in_tx_atomico(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    make_figure_two_faces(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    snprintf(loaded.label, sizeof loaded.label, "%s", "tetraedro");
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_update(store, &loaded, vcur, &v2));
    TEST_ASSERT_EQUAL_UINT64(2, v2);

    /* delete con la versione iniziale (stantia): CONFLICT, figura ancora intera */
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT, geo_store_figure_delete(store, f.id, v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_STRING("tetraedro", loaded.label);
    TEST_ASSERT_EQUAL_UINT64(2, vcur);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_rollback(store));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_figure_get(store, f.id, &loaded, &vcur));
}

/* Il rollback non scrive su disco nulla di parziale: su handle da file, dopo
 * rollback + riapertura dello store sullo stesso percorso, la figura e le sue
 * facce sono assenti e lo stesso id è di nuovo inseribile. È la prova che una
 * scrittura annullata non lascia una figura persistita a metà nemmeno sul file. */
static void test_tx_rollback_persistenza_su_file(void)
{
    char path[64];
    int fd;
    geo_store *file_store;
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version ver = 0;
    geo_store_version vcur = 0;

    make_figure_two_faces(&f, 3, 42, "cubo");

    (void)snprintf(path, sizeof path, "/tmp/geo_store_d10_XXXXXX");
    fd = mkstemp(path);
    TEST_ASSERT_TRUE_MESSAGE(fd >= 0, "mkstemp fallito: nessun percorso temporaneo");
    (void)close(fd);

    file_store = geo_store_create(path);
    TEST_ASSERT_NOT_NULL(file_store);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_begin(file_store));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(file_store, &f, &ver));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_tx_rollback(file_store));

    geo_store_destroy(file_store);
    file_store = geo_store_create(path);
    TEST_ASSERT_NOT_NULL(file_store);

    /* dopo la riapertura nessun residuo su figures né su faces */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(file_store, &f, &ver));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(file_store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT64(2, (uint64_t)loaded.face_count);

    geo_store_destroy(file_store);
    (void)unlink(path);
}

/* ------------------------------------------------------------ runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_tx_commit_rende_visibili_le_mutazioni);
    RUN_TEST(test_tx_rollback_annulla_le_mutazioni);
    RUN_TEST(test_tx_rollback_ripristina_stato_pre_begin);
    RUN_TEST(test_tx_rollback_dopo_commit_non_tocca_stato_committato);
    RUN_TEST(test_tx_begin_nidificato_rifiutato);
    RUN_TEST(test_tx_commit_senza_begin_rifiutato);
    RUN_TEST(test_tx_rollback_senza_begin_rifiutato);
    RUN_TEST(test_tx_rollback_figura_con_facce_atomico);
    RUN_TEST(test_tx_commit_figura_con_facce_completo);
    RUN_TEST(test_mutazione_fallita_in_tx_rollback_atomico);
    RUN_TEST(test_update_versione_stantia_in_tx_atomico);
    RUN_TEST(test_delete_versione_stantia_in_tx_atomico);
    RUN_TEST(test_tx_rollback_persistenza_su_file);
    return UNITY_END();
}
