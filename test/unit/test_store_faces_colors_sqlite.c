/*
 * Suite del mapping facce e colori su file (nodo D08, coppia RED di D09).
 *
 * Verifica il round-trip delle facce orientate e dei colori (figura e faccia)
 * del record geo_figure_record su un handle della porta repository da
 * geo_store_create(path) reale, cioè un file temporaneo, e la persistenza
 * attraverso la riapertura dello store sullo stesso percorso. È la suite
 * dedicata alle facce e ai colori che D06 (test_store_figure_sqlite.c) copre
 * solo parzialmente: qui gli invarianti sono testati esplicitamente e ai
 * limiti.
 *
 * Cosa verifica (record geo_figure_record di geo_figures.h, decisioni
 * A03/A08):
 *  - orientamento delle facce: l'ordine dei vertex_ids è significativo e va
 *    preservato in round-trip, anche per ordini non banali (triangolo {7,3,1},
 *    quad {2,4,6,8}), non solo per sequenze ordinate;
 *  - molte facce fino al cap GEO_FACES_PER_FIGURE_MAX, con l'ordine delle
 *    facce nel record conservato (faces[i] ritrovata nella stessa posizione);
 *  - colori di figura e di faccia con la distinzione presente/assente (A08):
 *    un colore nero {0,0,0} presente è distinto da assente dopo il round-trip
 *    (niente sentinella sul valore, il bit has_color è la presenza);
 *  - override di faccia persistito indipendentemente dal colore di figura
 *    (A08, UC-15): la porta salva entrambi; la regola di risoluzione
 *    eff(fig,f) = f.has_color ? f.color : (fig.has_color ? fig.color : assente)
 *    si applica all'adapter (E07), ma la porta deve preservare i due campi;
 *  - update che preserva l'override di faccia (D06 lo verifica solo per il
 *    colore di figura e il conteggio delle facce, non per gli override);
 *  - persistenza attraverso la riapertura dello store per facce e colori.
 *
 * Stato del mapping: D07 ha già implementato il mapping figura completo in
 * geo_store_sqlite.c, facce (tabella faces con face_index, v1..v4, has_color,
 * color_r/g/b) e colori di figura inclusi. Questa suite è quindi la verifica
 * esplicita e ai limiti di ciò che D07 ha incluso, non un RED su uno stub:
 * se un invariante qui smette di reggere, la suite diventa rossa e segnala la
 * regressione. D09 (mapping facce SQLite) resta nel grafo come la coppia di
 * questo nodo: se l'implementazione che serve è già quella di D07, il compito
 * di D09 è confermare che il mapping delle facce e dei colori sia completo e
 * allineato a questa suite (nessuna nuova tabella richiesta finché le facce
 * restano nel record figura).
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

#include <stdbool.h>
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

    (void)snprintf(store_path, sizeof store_path, "/tmp/geo_store_d08_XXXXXX");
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

/* Record figura azzerato con id, owner e label: la base su cui i test
 * appongono facce e colori. */
static void make_figure(geo_figure_record *f, uint64_t id, uint64_t owner,
                        const char *label)
{
    geo_figure_record zeroed = {0};

    *f = zeroed;
    f->id.value = id;
    f->owner.value = owner;
    (void)snprintf(f->label, sizeof f->label, "%s", label);
}

/* Inserta count punti con id da first a first+count-1, owner 42. Sono i punti
 * referenziati dalle facce dei record di prova: la porta non valida i
 * riferimenti (A04), ma la premessa resta realistica (A09). */
static void insert_referenced_points(uint64_t first, uint64_t count)
{
    geo_point_record p;
    geo_store_version ver = 0;
    uint64_t i;

    for (i = 0; i < count; ++i) {
        make_point(&p, first + i, 42, (double)(first + i), 0.0, 0.0);
        TEST_ASSERT_EQUAL(GEO_OK, geo_store_point_insert(store, &p, &ver));
    }
}

/* Appende una faccia al record: vertex_ids è la sequenza ordinata di riferimenti
 * a punti; l'ordine definisce l'orientamento (A03). Nessun colore (assente). */
static void add_face(geo_figure_record *f, const uint64_t *vertex_ids,
                     size_t vertex_count)
{
    geo_face *face;
    size_t i;

    TEST_ASSERT_TRUE(f->face_count < GEO_FACES_PER_FIGURE_MAX);
    face = &f->faces[f->face_count];
    face->vertex_count = vertex_count;
    for (i = 0; i < vertex_count; ++i) {
        face->vertex_ids[i].value = vertex_ids[i];
    }
    ++f->face_count;
}

/* Come add_face, più l'override di colore (A08, UC-15): has_color true e i
 * canali color. */
static void add_face_colored(geo_figure_record *f, const uint64_t *vertex_ids,
                             size_t vertex_count, uint8_t r, uint8_t g, uint8_t b)
{
    geo_face *face;

    add_face(f, vertex_ids, vertex_count);
    face = &f->faces[f->face_count - 1];
    face->has_color = true;
    face->color.r = r;
    face->color.g = g;
    face->color.b = b;
}

/* Verifica che la faccia got corrisponda alla faccia attesa: vertex_count e la
 * sequenza ordinata dei vertex_ids (orientamento, A03) e la coppia presenza +
 * colore (A08). È il predicato di round-trip della singola faccia. */
static void assert_face_equal(const geo_face *got, const uint64_t *vertex_ids,
                              size_t vertex_count, bool has_color,
                              uint8_t r, uint8_t g, uint8_t b)
{
    size_t i;

    TEST_ASSERT_EQUAL_UINT64((uint64_t)vertex_count, (uint64_t)got->vertex_count);
    for (i = 0; i < vertex_count; ++i) {
        TEST_ASSERT_EQUAL_UINT64(vertex_ids[i], got->vertex_ids[i].value);
    }
    TEST_ASSERT_EQUAL(has_color ? 1 : 0, got->has_color ? 1 : 0);
    TEST_ASSERT_EQUAL_UINT8(r, got->color.r);
    TEST_ASSERT_EQUAL_UINT8(g, got->color.g);
    TEST_ASSERT_EQUAL_UINT8(b, got->color.b);
}

/* -------------------------------------------------------------- facce */

/* L'orientamento è l'ordine dei vertex_ids (A03): un triangolo {7,3,1} e un
 * quad {2,4,6,8} devono tornare dal round-trip con lo stesso ordine, non solo
 * con lo stesso insieme di vertici. Un mapping che ordinasse o deduplicasse le
 * slot tradirebbe l'orientamento. */
static void test_facce_orientamento_preservato(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version ver = 0;
    geo_store_version vcur = 0;
    const uint64_t tri[3] = { 7, 3, 1 };
    const uint64_t quad[4] = { 2, 4, 6, 8 };
    const uint64_t tri2[3] = { 5, 9, 1 };

    insert_referenced_points(1, 9);
    make_figure(&f, 3, 42, "facce-orientate");
    add_face(&f, tri, 3);
    add_face(&f, quad, 4);
    add_face(&f, tri2, 3);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL_UINT64(1, ver);
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));

    TEST_ASSERT_EQUAL_UINT64(3, (uint64_t)loaded.face_count);
    assert_face_equal(&loaded.faces[0], tri, 3, false, 0, 0, 0);
    assert_face_equal(&loaded.faces[1], quad, 4, false, 0, 0, 0);
    assert_face_equal(&loaded.faces[2], tri2, 3, false, 0, 0, 0);
}

/* Molte facce fino al cap GEO_FACES_PER_FIGURE_MAX, con l'ordine delle facce
 * nel record conservato: faces[i] deve tornare nella posizione i con i suoi
 * vertex_ids. La faccia i usa {i+1, i+2, i+3}: id distinti per posizione, quindi
 * l'ordine è verificabile (un riordino o un drop sposterebbe gli id). */
static void test_facce_molte_fino_al_cap_ordine(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version ver = 0;
    geo_store_version vcur = 0;
    uint64_t i;

    insert_referenced_points(1, GEO_FACES_PER_FIGURE_MAX + 3);

    make_figure(&f, 4, 42, "cap-facce");
    for (i = 0; i < GEO_FACES_PER_FIGURE_MAX; ++i) {
        const uint64_t verts[3] = { i + 1, i + 2, i + 3 };
        add_face(&f, verts, 3);
    }
    TEST_ASSERT_EQUAL_UINT64((uint64_t)GEO_FACES_PER_FIGURE_MAX,
                             (uint64_t)f.face_count);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL_UINT64(1, ver);
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));

    TEST_ASSERT_EQUAL_UINT64((uint64_t)GEO_FACES_PER_FIGURE_MAX,
                             (uint64_t)loaded.face_count);
    for (i = 0; i < GEO_FACES_PER_FIGURE_MAX; ++i) {
        const uint64_t verts[3] = { i + 1, i + 2, i + 3 };
        assert_face_equal(&loaded.faces[i], verts, 3, false, 0, 0, 0);
    }
}

/* -------------------------------------------------------------- colori */

/* Presente-nero vs assente (A08): un colore nero {0,0,0} assegnato (figura e
 * faccia) è distinto da assente dopo il round-trip. Un mapping che usasse il
 * valore 0 come sentinella di assenza confonderebbe i due casi: il bit
 * has_color è la presenza. Una seconda figura senza colore resta assente. */
static void test_colore_nero_presente_distinto_da_assente(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version ver = 0;
    geo_store_version vcur = 0;
    const uint64_t tri[3] = { 1, 2, 3 };
    const uint64_t tri2[3] = { 2, 3, 4 };

    insert_referenced_points(1, 4);

    make_figure(&f, 5, 42, "nero");
    f.has_color = true;
    f.color.r = 0;
    f.color.g = 0;
    f.color.b = 0;
    add_face_colored(&f, tri, 3, 0, 0, 0); /* override nero presente */
    add_face(&f, tri2, 3); /* faccia senza override */

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));

    TEST_ASSERT_TRUE(loaded.has_color);
    TEST_ASSERT_EQUAL_UINT8(0, loaded.color.r);
    TEST_ASSERT_EQUAL_UINT8(0, loaded.color.g);
    TEST_ASSERT_EQUAL_UINT8(0, loaded.color.b);
    TEST_ASSERT_EQUAL_UINT64(2, (uint64_t)loaded.face_count);
    assert_face_equal(&loaded.faces[0], tri, 3, true, 0, 0, 0);
    assert_face_equal(&loaded.faces[1], tri2, 3, false, 0, 0, 0);

    /* Figura senza colore: has_color resta false, i canali azzerati. */
    {
        geo_figure_record f2;
        geo_figure_record loaded2;
        geo_store_version ver2 = 0;
        geo_store_version vcur2 = 0;

        make_figure(&f2, 6, 42, "senza-colore");
        TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f2, &ver2));
        TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f2.id, &loaded2, &vcur2));
        TEST_ASSERT_FALSE(loaded2.has_color);
        TEST_ASSERT_EQUAL_UINT8(0, loaded2.color.r);
        TEST_ASSERT_EQUAL_UINT8(0, loaded2.color.g);
        TEST_ASSERT_EQUAL_UINT8(0, loaded2.color.b);
    }
}

/* Override di faccia persistito indipendentemente dal colore di figura (A08,
 * UC-15): la porta salva entrambi, figura rossa con override verde sulla prima
 * faccia e nessun override sulla seconda. La regola di risoluzione eff(fig,f)
 * vive all'adapter (E07); qui si verifica che la porta preservi i due campi. */
static void test_override_faccia_persistito_indipendente(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version ver = 0;
    geo_store_version vcur = 0;
    const uint64_t tri[3] = { 1, 2, 3 };
    const uint64_t quad[4] = { 2, 4, 6, 8 };

    insert_referenced_points(1, 9);

    make_figure(&f, 7, 42, "override");
    f.has_color = true;
    f.color.r = 0xff; /* figura rossa */
    f.color.g = 0x00;
    f.color.b = 0x00;
    add_face_colored(&f, tri, 3, 0x00, 0xff, 0x00); /* override verde */
    add_face(&f, quad, 4); /* default di figura */

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));

    TEST_ASSERT_TRUE(loaded.has_color);
    TEST_ASSERT_EQUAL_UINT8(0xff, loaded.color.r);
    TEST_ASSERT_EQUAL_UINT8(0x00, loaded.color.g);
    TEST_ASSERT_EQUAL_UINT8(0x00, loaded.color.b);
    assert_face_equal(&loaded.faces[0], tri, 3, true, 0x00, 0xff, 0x00);
    assert_face_equal(&loaded.faces[1], quad, 4, false, 0, 0, 0);
}

/* Update che preserva l'override di faccia: dopo l'update (cambio del colore di
 * figura), l'override della faccia deve restare. D06 verifica l'update solo su
 * label, colore di figura e conteggio facce, non sugli override: è il gap che
 * questo test chiude (il ri-insert delle facce dell'update deve portarsi dietro
 * has_color e canali). */
static void test_update_preserva_override_faccia(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version v1 = 0;
    geo_store_version v2 = 0;
    geo_store_version vcur = 0;
    const uint64_t tri[3] = { 1, 2, 3 };

    insert_referenced_points(1, 4);

    make_figure(&f, 8, 42, "override-update");
    f.has_color = true;
    f.color.r = 0xff;
    f.color.g = 0x00;
    f.color.b = 0x00;
    add_face_colored(&f, tri, 3, 0x00, 0xff, 0x00);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &v1));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));

    loaded.color.r = 0x00; /* figura diventa blu */
    loaded.color.b = 0xff;
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_update(store, &loaded, vcur, &v2));
    TEST_ASSERT_EQUAL_UINT64(v1 + 1, v2);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_EQUAL_UINT8(0x00, loaded.color.r);
    TEST_ASSERT_EQUAL_UINT8(0xff, loaded.color.b);
    assert_face_equal(&loaded.faces[0], tri, 3, true, 0x00, 0xff, 0x00);
}

/* ----------------------------------------------------------- persistenza */

/* Facce e colori attraverso la riapertura: figura con colore nero presente,
 * override nero su una faccia, faccia senza override e facce fino al cap;
 * chiuso e riaperto lo store sullo stesso file, tutto intatto. È la prova che
 * il mapping persiste davvero facce e colori, non solo i metadati. */
static void test_persistenza_facce_colori_riapertura(void)
{
    geo_figure_record f;
    geo_figure_record loaded;
    geo_store_version ver = 0;
    geo_store_version vcur = 0;
    uint64_t i;

    insert_referenced_points(1, GEO_FACES_PER_FIGURE_MAX + 3);

    make_figure(&f, 9, 42, "persistenza-facce");
    f.has_color = true;
    f.color.r = 0;
    f.color.g = 0;
    f.color.b = 0;
    for (i = 0; i < GEO_FACES_PER_FIGURE_MAX; ++i) {
        const uint64_t verts[3] = { i + 1, i + 2, i + 3 };
        if (i == 0) {
            add_face_colored(&f, verts, 3, 0, 0, 0); /* override nero presente */
        } else {
            add_face(&f, verts, 3);
        }
    }

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_insert(store, &f, &ver));
    TEST_ASSERT_EQUAL_UINT64(1, ver);

    geo_store_destroy(store);
    store = geo_store_create(store_path);
    TEST_ASSERT_NOT_NULL(store);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_figure_get(store, f.id, &loaded, &vcur));
    TEST_ASSERT_TRUE(loaded.has_color);
    TEST_ASSERT_EQUAL_UINT8(0, loaded.color.r);
    TEST_ASSERT_EQUAL_UINT8(0, loaded.color.g);
    TEST_ASSERT_EQUAL_UINT8(0, loaded.color.b);
    TEST_ASSERT_EQUAL_UINT64((uint64_t)GEO_FACES_PER_FIGURE_MAX,
                             (uint64_t)loaded.face_count);
    for (i = 0; i < GEO_FACES_PER_FIGURE_MAX; ++i) {
        const uint64_t verts[3] = { i + 1, i + 2, i + 3 };
        if (i == 0) {
            assert_face_equal(&loaded.faces[i], verts, 3, true, 0, 0, 0);
        } else {
            assert_face_equal(&loaded.faces[i], verts, 3, false, 0, 0, 0);
        }
    }
    TEST_ASSERT_EQUAL_UINT64(1, vcur);
}

/* ------------------------------------------------------------ runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_facce_orientamento_preservato);
    RUN_TEST(test_facce_molte_fino_al_cap_ordine);
    RUN_TEST(test_colore_nero_presente_distinto_da_assente);
    RUN_TEST(test_override_faccia_persistito_indipendente);
    RUN_TEST(test_update_preserva_override_faccia);
    RUN_TEST(test_persistenza_facce_colori_riapertura);
    return UNITY_END();
}
