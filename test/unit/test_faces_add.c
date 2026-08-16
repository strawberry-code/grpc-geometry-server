/*
 * Suite unit per l'aggiunta di una faccia orientata a una figura (nodo C11,
 * coppia RED di C12).
 *
 * Contratto (UC-08 da A02; A03, A04, A06, A09): geo_figures_add_face aggiunge
 * alla figura una faccia come sequenza ordinata di riferimenti a punti
 * esistenti del registro points; l'ordine dei vertici definisce l'orientamento.
 * Accetta una faccia con 3..GEO_FACE_VERTEX_MAX vertici esistenti, nessun
 * duplicato e primo triangolo di ventaglio non collineare (A06, GEO_EPS).
 * Rifiuta: riferimenti a punti inesistenti (UC-08); facce con meno di 3
 * vertici, vertici duplicati o collineari (A03/A06); più di GEO_FACE_VERTEX_MAX
 * vertici; punti di owner diverso da quello della figura (A09, invariante
 * figura-punto); il superamento di GEO_FACES_PER_FIGURE_MAX; payload NULL e
 * figura inesistente.
 *
 * "Persistita" al livello servizio: dopo l'aggiunta geo_figures_get sulla
 * figura deve ritrovare la faccia con l'ordine preservato (face_count e
 * vertex_ids). La persistenza reale è del ramo D (D06/D07).
 *
 * Stato RED atteso con lo stub di C11 (geo_figures_add_face che fallisce
 * sempre): falliscono per asserzione i test di accettazione e persistenza
 * (esigono GEO_OK e la faccia nel registro), mentre i test di rifiuto passano
 * (lo stub non ha percorso di successo). C12 implementa la logica.
 *
 * Fuori perimetro (F12): il controllo che il chiamante possieda la figura
 * appartiene al confine gRPC, non al dominio.
 *
 * Runner della suite: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2).
 */

#include "unity.h"
#include "geo_figures.h"

#include <stddef.h>

void setUp(void);
void tearDown(void);

void setUp(void)
{
}

void tearDown(void)
{
}

/* Popola il registro points con tre punti non collineari dell'owner dato e ne
 * copia gli id in v. Costruisce la base per una faccia valida. */
static void crea_triangolo_owner(geo_points *pts, geo_owner_id owner,
                                 geo_point_id v[3])
{
    geo_point_record rec;

    geo_points_init(pts);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 0.0, 0.0, 0.0, &rec));
    v[0] = rec.id;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 1.0, 0.0, 0.0, &rec));
    v[1] = rec.id;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 0.0, 1.0, 0.0, &rec));
    v[2] = rec.id;
}

/* Una faccia con tre vertici esistenti non collineari è accettata e
 * restituisce l'ordine dei vertici in out. Con lo stub fallisce su GEO_OK. */
static void test_add_accetta_faccia_valida_e_ordina_vertici(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[3];
    geo_face face;

    crea_triangolo_owner(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "triangolo", &fig));
    face.vertex_count = 0;

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_add_face(&svc, &pts, fig.id, v, 3, &face));
    TEST_ASSERT_EQUAL_UINT64(3, face.vertex_count);
    TEST_ASSERT_EQUAL_UINT64(v[0].value, face.vertex_ids[0].value);
    TEST_ASSERT_EQUAL_UINT64(v[1].value, face.vertex_ids[1].value);
    TEST_ASSERT_EQUAL_UINT64(v[2].value, face.vertex_ids[2].value);
}

/* La faccia accettata è persistita nella figura: geo_figures_get la ritrova
 * con lo stesso ordine (orientamento preservato). Con lo stub fallisce su
 * GEO_OK nel primo add_face. */
static void test_add_persiste_faccia_ordinata_nella_figura(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_point_id v[3];
    geo_face face;

    crea_triangolo_owner(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "triangolo", &fig));

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_add_face(&svc, &pts, fig.id, v, 3, &face));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_EQUAL_UINT64(1, loaded.face_count);
    TEST_ASSERT_EQUAL_UINT64(3, loaded.faces[0].vertex_count);
    TEST_ASSERT_EQUAL_UINT64(v[0].value, loaded.faces[0].vertex_ids[0].value);
    TEST_ASSERT_EQUAL_UINT64(v[1].value, loaded.faces[0].vertex_ids[1].value);
    TEST_ASSERT_EQUAL_UINT64(v[2].value, loaded.faces[0].vertex_ids[2].value);
}

/* Un riferimento a un punto mai creato (id 999) non è nel registro punti:
 * la faccia viene rifiutata (UC-08 da A02). */
static void test_add_rifiuta_punto_inesistente(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[3];
    geo_face face;

    crea_triangolo_owner(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "triangolo", &fig));
    v[1].value = 999;

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_add_face(&svc, &pts, fig.id, v, 3,
                                               &face));
}

/* Faccia degenere: meno di 3 vertici viene rifiutata (A03). */
static void test_add_rifiuta_meno_di_tre_vertici(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[3];
    geo_face face;

    crea_triangolo_owner(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "triangolo", &fig));

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_add_face(&svc, &pts, fig.id, v, 2,
                                               &face));
}

/* Faccia degenere: vertici duplicati nella stessa faccia viene rifiutata
 * (A03). Il riferimento ripetuto allo stesso punto rende la faccia degenere. */
static void test_add_rifiuta_vertici_duplicati(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[3];
    geo_face face;

    crea_triangolo_owner(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "triangolo", &fig));
    v[1] = v[0]; /* il punto p0 compare due volte */

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_add_face(&svc, &pts, fig.id, v, 3,
                                               &face));
}

/* Faccia degenere: vertici collineari viene rifiutata (A03, A06 GEO_EPS: il
 * primo triangolo di ventaglio ha |u x v| <= eps|u||v|). */
static void test_add_rifiuta_vertici_collineari(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[3];
    geo_point_record rec;
    geo_face face;

    geo_points_init(&pts);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(&pts, (geo_owner_id){ .value = 7 },
                                        0.0, 0.0, 0.0, &rec));
    v[0] = rec.id;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(&pts, (geo_owner_id){ .value = 7 },
                                        1.0, 0.0, 0.0, &rec));
    v[1] = rec.id;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(&pts, (geo_owner_id){ .value = 7 },
                                        2.0, 0.0, 0.0, &rec));
    v[2] = rec.id;

    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "degenere", &fig));

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_add_face(&svc, &pts, fig.id, v, 3,
                                               &face));
}

/* Più di GEO_FACE_VERTEX_MAX vertici (fuori MVP) viene rifiutato. I vertici
 * sono punti esistenti: l'unico motivo di rifiuto è il superamento del cap. */
static void test_add_rifiuta_troppi_vertici(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[GEO_FACE_VERTEX_MAX + 1];
    geo_point_record rec;
    geo_face face;
    size_t i;

    geo_points_init(&pts);
    for (i = 0; i < GEO_FACE_VERTEX_MAX + 1; ++i) {
        TEST_ASSERT_EQUAL(GEO_OK,
                          geo_points_create(&pts, (geo_owner_id){ .value = 7 },
                                            (double)i, 0.0, 0.0, &rec));
        v[i] = rec.id;
    }

    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "quintuplo", &fig));

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_add_face(&svc, &pts, fig.id, v,
                                               GEO_FACE_VERTEX_MAX + 1,
                                               &face));
}

/* Invariante A09: la figura referenzia solo punti del proprio proprietario.
 * Una faccia che cita punti di un altro owner viene rifiutata. Il controllo
 * che il chiamante possieda la figura è invece del confine gRPC (F12). */
static void test_add_rifiuta_punti_altrui(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[3];
    geo_face face;

    /* Punti di Bob (8) su una figura di Alice (7). */
    crea_triangolo_owner(&pts, (geo_owner_id){ .value = 8 }, v);
    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "triangolo", &fig));

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_add_face(&svc, &pts, fig.id, v, 3,
                                               &face));
}

/* Una figura mai creata (id 999) non è nel registro figure: rifiutata. */
static void test_add_rifiuta_figura_inesistente(void)
{
    geo_figures svc;
    geo_points pts;
    geo_point_id v[3];
    geo_face face;

    crea_triangolo_owner(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_add_face(&svc, &pts,
                                               (geo_figure_id){ .value = 999 },
                                               v, 3, &face));
}

/* Raggiunto GEO_FACES_PER_FIGURE_MAX, la faccia successiva viene rifiutata.
 * Le facce possono condividere punti (A04: condivisione entro lo stesso
 * proprietario), quindi si riusa il triangolo per riempire il cap. */
static void test_add_rifiuta_cap_facce_raggiunto(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[3];
    geo_face face;
    size_t i;

    crea_triangolo_owner(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "cubo", &fig));

    for (i = 0; i < GEO_FACES_PER_FIGURE_MAX; ++i) {
        TEST_ASSERT_EQUAL(GEO_OK,
                          geo_figures_add_face(&svc, &pts, fig.id, v, 3,
                                               &face));
    }
    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_add_face(&svc, &pts, fig.id, v, 3,
                                               &face));
}

/* Payload NULL: servizio figure NULL viene rifiutato. */
static void test_add_rifiuta_servizio_null(void)
{
    geo_points pts;
    geo_point_id v[3];
    geo_face face;

    crea_triangolo_owner(&pts, (geo_owner_id){ .value = 1 }, v);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_add_face(NULL, &pts,
                                               (geo_figure_id){ .value = 1 },
                                               v, 3, &face));
}

/* Payload NULL: servizio punti NULL viene rifiutato. */
static void test_add_rifiuta_punti_null(void)
{
    geo_figures svc;
    geo_figure_record fig;
    geo_point_id v[3];
    geo_face face;

    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 1 },
                                         "triangolo", &fig));
    v[0].value = 1;
    v[1].value = 2;
    v[2].value = 3;

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_add_face(&svc, NULL, fig.id, v, 3,
                                               &face));
}

/* Payload NULL: sequenza vertici NULL viene rifiutata. */
static void test_add_rifiuta_vertici_null(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[3];
    geo_face face;

    crea_triangolo_owner(&pts, (geo_owner_id){ .value = 1 }, v);
    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 1 },
                                         "triangolo", &fig));

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_add_face(&svc, &pts, fig.id, NULL, 3,
                                               &face));
}

/* Payload NULL: out NULL viene rifiutato. */
static void test_add_rifiuta_out_null(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[3];

    crea_triangolo_owner(&pts, (geo_owner_id){ .value = 1 }, v);
    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 1 },
                                         "triangolo", &fig));

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_add_face(&svc, &pts, fig.id, v, 3,
                                               NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_add_accetta_faccia_valida_e_ordina_vertici);
    RUN_TEST(test_add_persiste_faccia_ordinata_nella_figura);
    RUN_TEST(test_add_rifiuta_punto_inesistente);
    RUN_TEST(test_add_rifiuta_meno_di_tre_vertici);
    RUN_TEST(test_add_rifiuta_vertici_duplicati);
    RUN_TEST(test_add_rifiuta_vertici_collineari);
    RUN_TEST(test_add_rifiuta_troppi_vertici);
    RUN_TEST(test_add_rifiuta_punti_altrui);
    RUN_TEST(test_add_rifiuta_figura_inesistente);
    RUN_TEST(test_add_rifiuta_cap_facce_raggiunto);
    RUN_TEST(test_add_rifiuta_servizio_null);
    RUN_TEST(test_add_rifiuta_punti_null);
    RUN_TEST(test_add_rifiuta_vertici_null);
    RUN_TEST(test_add_rifiuta_out_null);
    return UNITY_END();
}
