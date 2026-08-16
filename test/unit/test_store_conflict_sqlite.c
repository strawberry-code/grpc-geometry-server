/*
 * Suite del conflitto di modifica (nodo D12, coppia RED di D13).
 *
 * Verifica l'optimistic concurrency della porta repository (geo_store.h, D01)
 * sul mapping SQLite reale (D05 punti, D07 figure): un aggiornamento o una
 * cancellazione con versione obsoleta è rifiutato con GEO_ERR_CONFLICT (UC-18,
 * A07, A15 P3.1/P3.2/O4.2) e NON muta lo stato persistito (invariante X3 di
 * A15: su qualunque errore, nessun side effect, la risorsa resta con la
 * versione e i dati corretti). Copre il caso concorrenza reale (P3.2/O4.2) con
 * due handle aperti sullo stesso file: uno vince, l'altro ottiene CONFLICT e
 * può rilanciare con la versione corrente.
 *
 * Le suite D04 (store_point_sqlite) e D06 (store_figure_sqlite) coprono già il
 * singolo caso "versione stantia -> CONFLICT" per punto e figura; questa suite
 * aggiunge ciò che quelle non verificano esplicitamente:
 *  - l'invariante X3: dopo un CONFLICT la risorsa non è mutata (né dati né
 *    versione), sia su update sia su delete, punto e figura;
 *  - la concorrenza reale a due client (due handle sullo stesso file): la prima
 *    mutazione vince, la seconda con la versione ormai stantia -> CONFLICT, e
 *    rilanciando con la versione corrente riesce;
 *  - la monotonia della versione oltre il primo incremento (1 -> 2 -> 3),
 *    ritrovata dalla get;
 *  - il rifiuto dei NULL documentati dalla porta anche su update e delete
 *    (le suite esistenti coprono solo insert con NULL);
 *  - NOT_FOUND su risorsa assente, distinto da CONFLICT.
 *
 * Scelta del backend: SQLite su file temporaneo, come D04/D06. Il test di
 * concorrenza a due handle richiede uno stato condiviso dal file, che il fake
 * in memoria (D03) non offre (due geo_store_create(NULL) sono due stati
 * separati), quindi la suite NON è riusabile sul fake e non è coperta da
 * contract_store: è specifica del mapping su file, come le altre suite
 * store_*_sqlite.
 *
 * Isolamento: ogni test genera un percorso temporaneo unico in setUp
 * (mkstemp), apre un backend fresco su quel file e lo chiude in tearDown,
 * rimuovendo il file. I test di concorrenza aprono un secondo handle sullo
 * stesso percorso dentro il test e lo chiudono prima del tearDown. Nessuno
 * stato condiviso, nessuna dipendenza dall'ordine di esecuzione.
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

    (void)snprintf(store_path, sizeof store_path, "/tmp/geo_store_d12_XXXXXX");
    fd = mkstemp(store_path);
    TEST_ASSERT_TRUE_MESSAGE(fd >= 0, "mkstemp fallito: nessun percorso temporaneo");
    (void)close(fd);

    store = geo_store_create(store_path);
    TEST_ASSERT_NOT_NULL(store);
}

void tearDown(void)
{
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

/* ------------------------------------------------------------------ punti */

/* Update obsoleto -> CONFLICT e lo stato NON muta (X3): dopo il rifiuto la get
 * ritrova i dati e la versione della modifica riuscita, non quelli del
 * tentativo obsoleto. È la coppia "due letture, la prima vince, la seconda
 * fallisce senza effetti" (P3.1, UC-18). */
static void test_point_update_obsoleto_conflitto_stato_intatto(void)
{
    geo_point_record p;
    geo_point_record stale;
    geo_point_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;
    geo_store_version v_stale = 0;

    make_point(&p, 7, 42, 0.0, 0.0, 0.0);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &v1));
    TEST_ASSERT_EQUAL_UINT64(1, v1);

    /* due "client" leggono la stessa versione: entrambi hanno v1 */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT64(v1, vcur);
    stale = loaded;
    v_stale = vcur;

    /* il primo aggiorna con la versione letta: ok, versione 2 */
    loaded.coords.x = 1.0;
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_update(store, &loaded, vcur, &v2));
    TEST_ASSERT_EQUAL_UINT64(v1 + 1, v2);

    /* il secondo aggiorna con la versione ormai stantia: CONFLICT */
    stale.coords.x = 99.0;
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT,
                      geo_store_point_update(store, &stale, v_stale, &vcur));

    /* X3: la risorsa non è mutata dal tentativo fallito */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_DOUBLE(1.0, loaded.coords.x); /* modifica del primo, non 99.0 */
    TEST_ASSERT_EQUAL_DOUBLE(0.0, loaded.coords.y);
    TEST_ASSERT_EQUAL_UINT64(v2, vcur);             /* versione ancora 2, non 3 */
}

/* Delete obsoleto -> CONFLICT e la risorsa NON viene rimossa (X3): resta
 * presente con la versione e i dati corretti. */
static void test_point_delete_obsoleto_conflitto_stato_intatto(void)
{
    geo_point_record p;
    geo_point_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 0.0, 0.0, 0.0);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    loaded.coords.x = 5.0;
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_update(store, &loaded, vcur, &v2));

    /* delete con la versione di prima dell'update: CONFLICT */
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT, geo_store_point_delete(store, p.id, v1));

    /* X3: la risorsa esiste ancora, con la modifica riuscita e la versione 2 */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_DOUBLE(5.0, loaded.coords.x);
    TEST_ASSERT_EQUAL_UINT64(v2, vcur);
}

/* ---------------------------------------------------------------- figure */

/* Stessa invariante X3 sull'update della figura: CONFLICT su versione stantia
 * e nessuna mutazione dello stato persistito (label e versione restano quelli
 * della modifica riuscita). */
static void test_figure_update_obsoleto_conflitto_stato_intatto(void)
{
    geo_figure_record f;
    geo_figure_record stale;
    geo_figure_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;
    geo_store_version v_stale = 0;

    make_figure(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));
    TEST_ASSERT_EQUAL_UINT64(1, v1);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT64(v1, vcur);
    stale = loaded;
    v_stale = vcur;

    (void)snprintf(loaded.label, sizeof loaded.label, "%s", "tetraedro");
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_update(store, &loaded, vcur, &v2));
    TEST_ASSERT_EQUAL_UINT64(v1 + 1, v2);

    (void)snprintf(stale.label, sizeof stale.label, "%s", "triangolo");
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT,
                      geo_store_figure_update(store, &stale, v_stale, &vcur));

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_STRING("tetraedro", loaded.label); /* non "triangolo" */
    TEST_ASSERT_EQUAL_UINT64(v2, vcur);
}

/* Delete obsoleto della figura -> CONFLICT e la figura resta persistita con
 * le facce e la versione correnti. */
static void test_figure_delete_obsoleto_conflitto_stato_intatto(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    make_figure(&f, 3, 42, "cubo");

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    (void)snprintf(loaded.label, sizeof loaded.label, "%s", "tetraedro");
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_update(store, &loaded, vcur, &v2));

    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT, geo_store_figure_delete(store, f.id, v1));

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_STRING("tetraedro", loaded.label);
    TEST_ASSERT_EQUAL_UINT64(v2, vcur);
}

/* ------------------------------------------------------------- concorrenza */

/* Due client sulla stessa risorsa (P3.2/O4.2): due handle sullo stesso file.
 * Entrambi leggono la versione 1; il primo aggiorna e vince; il secondo con la
 * versione stantia -> CONFLICT, poi rilancia con la versione corrente e riesce.
 * Il valore finale è quello del secondo, versione 3: l'optimistic concurrency
 * non perde l'aggiornamento del perdente che rilancia. */
static void test_concorrenza_due_client_update(void)
{
    geo_store *second;
    geo_point_record p;
    geo_point_record loaded_a;
    geo_point_record loaded_b;
    geo_store_version v1 = 0;
    geo_store_version va = 0;
    geo_store_version vb = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 0.0, 0.0, 0.0);
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &v1));

    second = geo_store_create(store_path);
    TEST_ASSERT_NOT_NULL(second);

    /* entrambi leggono la stessa versione */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded_a, &va));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(second, p.id, &loaded_b, &vb));
    TEST_ASSERT_EQUAL_UINT64(va, vb);

    /* il client A aggiorna con la versione letta: vince */
    loaded_a.coords.x = 1.0;
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_update(store, &loaded_a, va, &va));
    TEST_ASSERT_EQUAL_UINT64(2, va);

    /* il client B aggiorna con la versione ormai stantia: CONFLICT */
    loaded_b.coords.x = 2.0;
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT,
                      geo_store_point_update(second, &loaded_b, vb, &vcur));

    /* B rilancia con la versione corrente: la get ricarica il record dal DB
     * (x = 1.0, la modifica di A), quindi la modifica di B va riapplicata prima
     * dell'update; poi riesce */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(second, p.id, &loaded_b, &vb));
    TEST_ASSERT_EQUAL_UINT64(2, vb);
    loaded_b.coords.x = 2.0;
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_update(second, &loaded_b, vb, &vb));
    TEST_ASSERT_EQUAL_UINT64(3, vb);

    /* il valore finale è quello di B, visibile anche da A */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded_a, &vcur));
    TEST_ASSERT_EQUAL_DOUBLE(2.0, loaded_a.coords.x);
    TEST_ASSERT_EQUAL_UINT64(3, vcur);

    geo_store_destroy(second);
}

/* Due client, delete concorrente: il primo (con la versione corrente) vince e
 * rimuove; il secondo, che aveva letto prima, con la versione stantia ottiene
 * CONFLICT se la risorsa esiste ancora (modifica concorrente) o NOT_FOUND se
 * nel frattempo è stata rimossa. La versione stantia con risorsa ancora
 * presente -> CONFLICT e la risorsa non viene rimossa dal tentativo fallito. */
static void test_concorrenza_due_client_delete(void)
{
    geo_store *second;
    geo_point_record p;
    geo_point_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 0.0, 0.0, 0.0);
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &v1));

    second = geo_store_create(store_path);
    TEST_ASSERT_NOT_NULL(second);

    /* il primo avanza la risorsa alla versione 2 */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    loaded.coords.x = 5.0;
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_update(store, &loaded, vcur, &v2));

    /* il secondo tenta il delete con la versione 1, ormai stantia: CONFLICT e
     * la risorsa NON viene rimossa (X3) */
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT, geo_store_point_delete(second, p.id, v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT64(v2, vcur);

    /* il primo vince con la versione corrente: la risorsa sparisce per tutti */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_delete(store, p.id, v2));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_point_get(second, p.id, &loaded, &vcur));

    geo_store_destroy(second);
}

/* Due client sulla stessa figura (P3.2/O4.2): stesso schema del punto. Il primo
 * aggiorna e vince; il secondo con la versione stantia -> CONFLICT; il rilancio
 * con la versione corrente richiede che il mapping rilasci le lock di lettura
 * residue (figure_exists), altrimenti la scrittura inciampa in un errore del
 * backend. È la controparte figura dei test su punto. */
static void test_concorrenza_due_client_figure_update(void)
{
    geo_store *second;
    geo_figure_record f;
    geo_figure_record loaded_a;
    geo_figure_record loaded_b;
    geo_store_version v1 = 0;
    geo_store_version va = 0;
    geo_store_version vb = 0;
    geo_store_version vcur = 0;

    make_figure(&f, 3, 42, "cubo");
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));

    second = geo_store_create(store_path);
    TEST_ASSERT_NOT_NULL(second);

    /* entrambi leggono la stessa versione */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded_a, &va));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(second, f.id, &loaded_b, &vb));
    TEST_ASSERT_EQUAL_UINT64(va, vb);

    /* il client A aggiorna con la versione letta: vince */
    (void)snprintf(loaded_a.label, sizeof loaded_a.label, "%s", "tetraedro");
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_update(store, &loaded_a, va, &va));
    TEST_ASSERT_EQUAL_UINT64(2, va);

    /* il client B aggiorna con la versione ormai stantia: CONFLICT */
    (void)snprintf(loaded_b.label, sizeof loaded_b.label, "%s", "triangolo");
    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT,
                      geo_store_figure_update(second, &loaded_b, vb, &vcur));

    /* B rilancia con la versione corrente: la get ricarica il record dal DB
     * (label di A), quindi la modifica di B va riapplicata; poi riesce */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(second, f.id, &loaded_b, &vb));
    TEST_ASSERT_EQUAL_UINT64(2, vb);
    (void)snprintf(loaded_b.label, sizeof loaded_b.label, "%s", "triangolo");
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_update(second, &loaded_b, vb, &vb));
    TEST_ASSERT_EQUAL_UINT64(3, vb);

    /* il valore finale è quello di B, visibile anche da A */
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded_a, &vcur));
    TEST_ASSERT_EQUAL_STRING("triangolo", loaded_a.label);
    TEST_ASSERT_EQUAL_UINT64(3, vcur);

    geo_store_destroy(second);
}

/* --------------------------------------------------------------- monotonia */

/* La versione è monotona per record: insert 1, update 2, update 3, e la get
 * ritrova il valore corrente a ogni passo. È il contratto della porta
 * (geo_store.h, D01) che D12/D13 verificano oltre il singolo incremento. */
static void test_versione_monotona_incrementi(void)
{
    geo_point_record p;
    geo_point_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version v3 = 0;
    geo_store_version vcur = 0;

    make_point(&p, 7, 42, 0.0, 0.0, 0.0);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &v1));
    TEST_ASSERT_EQUAL_UINT64(1, v1);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT64(1, vcur);
    loaded.coords.x = 1.0;
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_update(store, &loaded, vcur, &v2));
    TEST_ASSERT_EQUAL_UINT64(2, v2);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT64(2, vcur);
    loaded.coords.y = 2.0;
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_update(store, &loaded, vcur, &v3));
    TEST_ASSERT_EQUAL_UINT64(3, v3);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_get(store, p.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT64(3, vcur);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, loaded.coords.x);
    TEST_ASSERT_EQUAL_DOUBLE(2.0, loaded.coords.y);
}

/* ------------------------------------------------------------- NOT_FOUND */

/* Mutazione su risorsa inesistente -> NOT_FOUND, distinto da CONFLICT (A07):
 * l'assenza della risorsa non è un conflitto di versione. Vale per update e
 * delete, punto e figura. */
static void test_mutazione_assente_not_found(void)
{
    geo_point_record p;
    geo_figure_record f;
    geo_store_version ver = 0;

    make_point(&p, 999, 42, 0.0, 0.0, 0.0);
    make_figure(&f, 999, 42, "fantasma");

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_point_update(store, &p, 1, &ver));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_point_delete(store, p.id, 1));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_figure_update(store, &f, 1, &ver));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_store_figure_delete(store, f.id, 1));
}

/* -------------------------------------------------------------- NULL confini */

/* I NULL documentati dalla porta valgono anche su update e delete (non solo su
 * insert, che le suite D04/D06 già coprono): point/figure NULL, out_version
 * NULL e store NULL -> INVALID_ARG, senza crash. */
static void test_mutazione_input_null(void)
{
    geo_point_record p;
    geo_figure_record f;
    geo_store_version ver = 0;

    make_point(&p, 7, 42, 0.0, 0.0, 0.0);
    make_figure(&f, 3, 42, "cubo");

    /* update: record NULL e out_version NULL */
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_store_point_update(store, NULL, 1, &ver));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_store_point_update(store, &p, 1, NULL));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_store_figure_update(store, NULL, 1, &ver));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_store_figure_update(store, &f, 1, NULL));

    /* delete: store NULL (il flag INVALID_ARG del backend SQLite) */
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_store_point_delete(NULL, p.id, 1));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_store_figure_delete(NULL, f.id, 1));
}

/* ------------------------------------------------------------ runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_point_update_obsoleto_conflitto_stato_intatto);
    RUN_TEST(test_point_delete_obsoleto_conflitto_stato_intatto);
    RUN_TEST(test_figure_update_obsoleto_conflitto_stato_intatto);
    RUN_TEST(test_figure_delete_obsoleto_conflitto_stato_intatto);
    RUN_TEST(test_concorrenza_due_client_update);
    RUN_TEST(test_concorrenza_due_client_delete);
    RUN_TEST(test_concorrenza_due_client_figure_update);
    RUN_TEST(test_versione_monotona_incrementi);
    RUN_TEST(test_mutazione_assente_not_found);
    RUN_TEST(test_mutazione_input_null);
    return UNITY_END();
}
