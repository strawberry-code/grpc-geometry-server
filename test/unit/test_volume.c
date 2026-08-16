/*
 * Suite unit per il calcolo del volume di una figura (nodo C15, coppia RED di
 * C16).
 *
 * Contratto (A03, A05, A06, A07): geo_figures_measure_volume calcola il volume
 * solo dei solidi chiusi e orientati coerentemente (SOLID). Valida la topologia
 * con geo_figures_validate_topology; se la figura è piana aperta (PLANAR_OPEN,
 * il triangolo) fallisce con GEO_ERR_VOLUME_NOT_COMPUTABLE; se è degenere o
 * topologicamente invalida propaga GEO_ERR_DEGENERATE/GEO_ERR_TOPOLOGY.
 * Riferimenti di volume noto (A05): cubo unitario -> 1, cubo di spigolo 2 -> 8,
 * tetraedro retto unitario -> 1/6, triangolo unitario -> volume non calcolabile.
 *
 * Confronto in tolleranza (A06): |calcolato - atteso| <= atol + rtol*|atteso|
 * con atol = rtol = 1e-12. I riferimenti sono esatti a mezzo ulp a scala 1,
 * quindi la tolleranza ha margine deterministico (stesso input, stesso output).
 *
 * Stato RED atteso con lo stub di C15 (geo_figures_measure_volume che fallisce
 * sempre con GEO_ERR_INVALID_ARG): falliscono per asserzione i test di
 * accettazione (esigono GEO_OK e il volume noto) e quelli che esigono i codici
 * specifici (VOLUME_NOT_COMPUTABLE, DEGENERATE, TOPOLOGY); passano solo i test
 * generici di rifiuto (figura inesistente, payload NULL). C16 implementa la
 * logica in place.
 *
 * Runner della suite: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2).
 */

#include "unity.h"
#include "geo_figures.h"

#include <math.h>
#include <stddef.h>

void setUp(void);
void tearDown(void);

void setUp(void)
{
}

void tearDown(void)
{
}

/* Crea un punto dell'owner dato e ne copia l'id in out. */
static void crea_punto(geo_points *pts, geo_owner_id owner, double x,
                       double y, double z, geo_point_id *out)
{
    geo_point_record rec;

    TEST_ASSERT_EQUAL(GEO_OK, geo_points_create(pts, owner, x, y, z, &rec));
    *out = rec.id;
}

/* Inizializza il servizio figure e crea la figura dell'owner dato. */
static void crea_figura(geo_figures *svc, geo_owner_id owner,
                        const char *label, geo_figure_record *out)
{
    geo_figures_init(svc);
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_create(svc, owner, label, out));
}

/* Aggiunge una faccia (triangolo o quad), asserendo che la costruzione la
 * accetta. L'ordine dei vertici è l'orientamento (A03). */
static void aggiungi_faccia(geo_figures *svc, geo_points *pts,
                            geo_figure_id fid, const geo_point_id *ids,
                            size_t vertex_count)
{
    geo_face face;

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_add_face(svc, pts, fid, ids, vertex_count,
                                           &face));
}

/* Asserisce che il volume della figura sia atteso entro atol+rtol (A06). */
static void assert_volume(geo_figures *svc, geo_points *pts,
                          geo_figure_id fid, double atteso)
{
    double vol = 0.0;
    double delta = 1e-12 + 1e-12 * fabs(atteso);

    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_measure_volume(svc, pts, fid, &vol));
    TEST_ASSERT_DOUBLE_WITHIN(delta, atteso, vol);
}

/* Vertici del cubo di spigolo e traslato di (ox,oy,oz), in c[8][3]. Ordine:
 * base z=oz (c0..c3 in senso antiorario da +z), poi i corrispondenti z=oz+e
 * (c4..c7). */
static void cubo_cornici(double e, double ox, double oy, double oz,
                         double c[8][3])
{
    c[0][0] = ox;     c[0][1] = oy;     c[0][2] = oz;
    c[1][0] = ox + e; c[1][1] = oy;     c[1][2] = oz;
    c[2][0] = ox + e; c[2][1] = oy + e; c[2][2] = oz;
    c[3][0] = ox;     c[3][1] = oy + e; c[3][2] = oz;
    c[4][0] = ox;     c[4][1] = oy;     c[4][2] = oz + e;
    c[5][0] = ox + e; c[5][1] = oy;     c[5][2] = oz + e;
    c[6][0] = ox + e; c[6][1] = oy + e; c[6][2] = oz + e;
    c[7][0] = ox;     c[7][1] = oy + e; c[7][2] = oz + e;
}

/* Crea gli 8 punti del cubo dalle coordinate, id in v[0..7]. */
static void cubo_punti(geo_points *pts, geo_owner_id owner,
                       /* il parametro è non-const: in C11 pre-C23 GCC -Wpedantic
                        * rifiuta la conversione double (*)[3] -> const double (*)[3]
                        * (qualificatore sugli elementi d'array); fix B05. */
                       double c[8][3], geo_point_id v[8])
{
    size_t i;

    geo_points_init(pts);
    for (i = 0; i < 8; ++i) {
        crea_punto(pts, owner, c[i][0], c[i][1], c[i][2], &v[i]);
    }
}

/* Aggiunge al cubo la faccia quadrata (v[a],v[b],v[c],v[d]), asserendo che la
 * costruzione la accetta. L'ordine dei vertici è l'orientamento (A03). */
static void cubo_faccia(geo_figures *svc, geo_points *pts, geo_figure_id fid,
                        const geo_point_id v[8], int a, int b, int c, int d)
{
    geo_point_id q[4];

    q[0] = v[a];
    q[1] = v[b];
    q[2] = v[c];
    q[3] = v[d];
    aggiungi_faccia(svc, pts, fid, q, 4);
}

/* Costruisce il cubo chiuso di 6 facce quads orientate (normali uscenti) dai
 * punti v già creati. È il riferimento di topologia valida (SOLID, A03). */
static void costruisci_cubo(geo_figures *svc, geo_points *pts,
                            geo_owner_id owner, const geo_point_id v[8],
                            geo_figure_id *fid)
{
    geo_figure_record fig;

    crea_figura(svc, owner, "cubo", &fig);
    *fid = fig.id;
    cubo_faccia(svc, pts, fig.id, v, 0, 3, 2, 1); /* base z=oz,   n=(0,0,-1) */
    cubo_faccia(svc, pts, fig.id, v, 4, 5, 6, 7); /* top  z=oz+e, n=(0,0, 1) */
    cubo_faccia(svc, pts, fig.id, v, 0, 1, 5, 4); /* y=oy,       n=(0,-1,0) */
    cubo_faccia(svc, pts, fig.id, v, 2, 3, 7, 6); /* y=oy+e,     n=(0, 1,0) */
    cubo_faccia(svc, pts, fig.id, v, 0, 4, 7, 3); /* x=ox,       n=(-1,0,0) */
    cubo_faccia(svc, pts, fig.id, v, 1, 2, 6, 5); /* x=ox+e,     n=( 1,0,0) */
}

/* Costruisce il tetraedro retto unitario (vertici origine, (1,0,0), (0,1,0),
 * (0,0,1)), 4 facce triangolari orientate uscenti: volume noto 1/6 (A05). */
static void costruisci_tetraedro(geo_figures *svc, geo_points *pts,
                                 geo_owner_id owner, geo_figure_id *fid)
{
    geo_figure_record fig;
    geo_point_id v[4];
    geo_point_id tri[3];

    geo_points_init(pts);
    crea_punto(pts, owner, 0.0, 0.0, 0.0, &v[0]);
    crea_punto(pts, owner, 1.0, 0.0, 0.0, &v[1]);
    crea_punto(pts, owner, 0.0, 1.0, 0.0, &v[2]);
    crea_punto(pts, owner, 0.0, 0.0, 1.0, &v[3]);
    crea_figura(svc, owner, "tetraedro", &fig);
    *fid = fig.id;

    tri[0] = v[0]; tri[1] = v[2]; tri[2] = v[1]; /* base z=0, n=(0,0,-1) */
    aggiungi_faccia(svc, pts, fig.id, tri, 3);
    tri[0] = v[0]; tri[1] = v[1]; tri[2] = v[3]; /* y=0,       n=(0,-1,0) */
    aggiungi_faccia(svc, pts, fig.id, tri, 3);
    tri[0] = v[0]; tri[1] = v[3]; tri[2] = v[2]; /* x=0,       n=(-1,0,0) */
    aggiungi_faccia(svc, pts, fig.id, tri, 3);
    tri[0] = v[1]; tri[1] = v[2]; tri[2] = v[3]; /* slant,     n=(1,1,1)  */
    aggiungi_faccia(svc, pts, fig.id, tri, 3);
}

/* Costruisce il triangolo unitario (v0=(0,0,0), v1=(1,0,0), v2=(0,1,0)),
 * figura piana aperta: area 1/2, volume non calcolabile (A03/A05/A07). */
static void costruisci_triangolo(geo_figures *svc, geo_points *pts,
                                 geo_owner_id owner, geo_figure_id *fid)
{
    geo_figure_record fig;
    geo_point_id v[3];

    geo_points_init(pts);
    crea_punto(pts, owner, 0.0, 0.0, 0.0, &v[0]);
    crea_punto(pts, owner, 1.0, 0.0, 0.0, &v[1]);
    crea_punto(pts, owner, 0.0, 1.0, 0.0, &v[2]);
    crea_figura(svc, owner, "triangolo", &fig);
    *fid = fig.id;
    aggiungi_faccia(svc, pts, fig.id, v, 3);
}

/* Il cubo unitario (spigolo 1) ha volume 1 (A05). */
static void test_volume_cubo_unitario(void)
{
    geo_figures svc;
    geo_points pts;
    double c[8][3];
    geo_point_id v[8];
    geo_figure_id fid;

    cubo_cornici(1.0, 0.0, 0.0, 0.0, c);
    cubo_punti(&pts, (geo_owner_id){ .value = 7 }, c, v);
    costruisci_cubo(&svc, &pts, (geo_owner_id){ .value = 7 }, v, &fid);

    assert_volume(&svc, &pts, fid, 1.0);
}

/* Il cubo di spigolo 2 ha volume 8 (A05). */
static void test_volume_cubo_spigolo_2(void)
{
    geo_figures svc;
    geo_points pts;
    double c[8][3];
    geo_point_id v[8];
    geo_figure_id fid;

    cubo_cornici(2.0, 0.0, 0.0, 0.0, c);
    cubo_punti(&pts, (geo_owner_id){ .value = 7 }, c, v);
    costruisci_cubo(&svc, &pts, (geo_owner_id){ .value = 7 }, v, &fid);

    assert_volume(&svc, &pts, fid, 8.0);
}

/* Il tetraedro retto unitario ha volume 1/6 (A05). */
static void test_volume_tetraedro_unitario(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_id fid;

    costruisci_tetraedro(&svc, &pts, (geo_owner_id){ .value = 7 }, &fid);

    assert_volume(&svc, &pts, fid, 1.0 / 6.0);
}

/* Il volume è invariante per rotazioni e traslazioni (A06: stesso solido
 * ruotato di 90° attorno a z e traslato, volume identico). */
static void test_volume_invariante_rotazione_traslazione(void)
{
    geo_figures svc;
    geo_points pts;
    double c[8][3];
    double cr[8][3];
    geo_point_id v[8];
    geo_figure_id fid;
    size_t i;

    cubo_cornici(1.0, 0.0, 0.0, 0.0, c);
    for (i = 0; i < 8; ++i) {
        /* Rotazione propria di 90° attorno a z: (x,y,z) -> (-y,x,z), poi
         * traslazione di (10,-20,30). Preserva orientamento e volume. */
        cr[i][0] = -c[i][1] + 10.0;
        cr[i][1] = c[i][0] - 20.0;
        cr[i][2] = c[i][2] + 30.0;
    }
    cubo_punti(&pts, (geo_owner_id){ .value = 7 }, cr, v);
    costruisci_cubo(&svc, &pts, (geo_owner_id){ .value = 7 }, v, &fid);

    assert_volume(&svc, &pts, fid, 1.0);
}

/* Il volume è invariante alla scala (A06: figura 1e-6 all'origine, volume
 * (1e-6)^3, dentro la fascia di precisione dichiarata). */
static void test_volume_invariante_scala(void)
{
    geo_figures svc;
    geo_points pts;
    double c[8][3];
    geo_point_id v[8];
    geo_figure_id fid;

    cubo_cornici(1e-6, 0.0, 0.0, 0.0, c);
    cubo_punti(&pts, (geo_owner_id){ .value = 7 }, c, v);
    costruisci_cubo(&svc, &pts, (geo_owner_id){ .value = 7 }, v, &fid);

    assert_volume(&svc, &pts, fid, 1e-18);
}

/* Il triangolo, figura piana aperta, non ha volume: errore di dominio
 * GEO_ERR_VOLUME_NOT_COMPUTABLE (A05/A07). */
static void test_volume_triangolo_non_calcolabile(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_id fid;
    double vol = 0.0;

    costruisci_triangolo(&svc, &pts, (geo_owner_id){ .value = 7 }, &fid);

    TEST_ASSERT_EQUAL(GEO_ERR_VOLUME_NOT_COMPUTABLE,
                      geo_figures_measure_volume(&svc, &pts, fid, &vol));
}

/* Una figura senza facce è vuota, degenere per A03: GEO_ERR_DEGENERATE
 * propagato dalla validazione topologica. */
static void test_volume_rifiuta_figura_vuota(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    double vol = 0.0;

    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "vuota", &fig);
    geo_points_init(&pts);

    TEST_ASSERT_EQUAL(GEO_ERR_DEGENERATE,
                      geo_figures_measure_volume(&svc, &pts, fig.id, &vol));
}

/* Cubo senza la faccia top: bordo aperto su mesh non planare, topologia non
 * valida (A03): GEO_ERR_TOPOLOGY propagato dalla validazione. */
static void test_volume_rifiuta_topologia_invalida(void)
{
    geo_figures svc;
    geo_points pts;
    double c[8][3];
    geo_point_id v[8];
    geo_figure_record fig;
    double vol = 0.0;

    cubo_cornici(1.0, 0.0, 0.0, 0.0, c);
    cubo_punti(&pts, (geo_owner_id){ .value = 7 }, c, v);
    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "cubo aperto", &fig);
    cubo_faccia(&svc, &pts, fig.id, v, 0, 3, 2, 1); /* base */
    cubo_faccia(&svc, &pts, fig.id, v, 0, 1, 5, 4); /* y=0  */
    cubo_faccia(&svc, &pts, fig.id, v, 2, 3, 7, 6); /* y=1  */
    cubo_faccia(&svc, &pts, fig.id, v, 0, 4, 7, 3); /* x=0  */
    cubo_faccia(&svc, &pts, fig.id, v, 1, 2, 6, 5); /* x=1  */

    TEST_ASSERT_EQUAL(GEO_ERR_TOPOLOGY,
                      geo_figures_measure_volume(&svc, &pts, fig.id, &vol));
}

/* Quad con il secondo triangolo di ventaglio collineare: add_face valida solo
 * il primo triangolo, quindi la faccia passa la costruzione; la validazione la
 * rifiuta come degenere (A03/A06): GEO_ERR_DEGENERATE propagato. */
static void test_volume_rifiuta_faccia_degenere(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[4];
    geo_point_id q[4];
    double vol = 0.0;

    geo_points_init(&pts);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 0.0, 0.0, &v[0]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 1.0, 0.0, 0.0, &v[1]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 1.0, 0.0, &v[2]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 2.0, 0.0, &v[3]);
    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "quad collineare", &fig);
    q[0] = v[0]; q[1] = v[1]; q[2] = v[2]; q[3] = v[3];
    aggiungi_faccia(&svc, &pts, fig.id, q, 4);

    TEST_ASSERT_EQUAL(GEO_ERR_DEGENERATE,
                      geo_figures_measure_volume(&svc, &pts, fig.id, &vol));
}

/* Cubo con tutte le facce invertite: normali entranti ma orientamento coerente
 * (A03). Il volume firmato è negativo e si accetta il valore assoluto (A05). */
static void test_volume_orientamento_interno(void)
{
    geo_figures svc;
    geo_points pts;
    double c[8][3];
    geo_point_id v[8];
    geo_figure_record fig;

    cubo_cornici(1.0, 0.0, 0.0, 0.0, c);
    cubo_punti(&pts, (geo_owner_id){ .value = 7 }, c, v);
    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "cubo interno", &fig);
    cubo_faccia(&svc, &pts, fig.id, v, 0, 1, 2, 3); /* base invertita */
    cubo_faccia(&svc, &pts, fig.id, v, 4, 7, 6, 5); /* top  invertita */
    cubo_faccia(&svc, &pts, fig.id, v, 0, 4, 5, 1); /* y=0  invertita */
    cubo_faccia(&svc, &pts, fig.id, v, 2, 6, 7, 3); /* y=1  invertita */
    cubo_faccia(&svc, &pts, fig.id, v, 0, 3, 7, 4); /* x=0  invertita */
    cubo_faccia(&svc, &pts, fig.id, v, 1, 5, 6, 2); /* x=1  invertita */

    assert_volume(&svc, &pts, fig.id, 1.0);
}

/* Figura mai creata (id 999): non è nel registro figure, rifiutata con
 * GEO_ERR_INVALID_ARG come geo_figures_get/add_face (il raffinement a
 * GEO_ERR_NOT_FOUND è di A07, non di questo nodo). */
static void test_volume_rifiuta_figura_inesistente(void)
{
    geo_figures svc;
    geo_points pts;
    double vol = 0.0;

    geo_points_init(&pts);
    geo_figures_init(&svc);

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_figures_measure_volume(
                          &svc, &pts, (geo_figure_id){ .value = 999 }, &vol));
}

/* Payload NULL: servizio figure NULL viene rifiutato. */
static void test_volume_rifiuta_servizio_null(void)
{
    geo_points pts;
    double vol = 0.0;

    geo_points_init(&pts);

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_figures_measure_volume(
                          NULL, &pts, (geo_figure_id){ .value = 1 }, &vol));
}

/* Payload NULL: servizio punti NULL viene rifiutato. */
static void test_volume_rifiuta_punti_null(void)
{
    geo_figures svc;
    geo_figure_record fig;
    double vol = 0.0;

    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "figura", &fig);

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_figures_measure_volume(&svc, NULL, fig.id, &vol));
}

/* Payload NULL: out NULL viene rifiutato. */
static void test_volume_rifiuta_out_null(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;

    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "figura", &fig);
    geo_points_init(&pts);

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_figures_measure_volume(&svc, &pts, fig.id, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_volume_cubo_unitario);
    RUN_TEST(test_volume_cubo_spigolo_2);
    RUN_TEST(test_volume_tetraedro_unitario);
    RUN_TEST(test_volume_invariante_rotazione_traslazione);
    RUN_TEST(test_volume_invariante_scala);
    RUN_TEST(test_volume_triangolo_non_calcolabile);
    RUN_TEST(test_volume_rifiuta_figura_vuota);
    RUN_TEST(test_volume_rifiuta_topologia_invalida);
    RUN_TEST(test_volume_rifiuta_faccia_degenere);
    RUN_TEST(test_volume_orientamento_interno);
    RUN_TEST(test_volume_rifiuta_figura_inesistente);
    RUN_TEST(test_volume_rifiuta_servizio_null);
    RUN_TEST(test_volume_rifiuta_punti_null);
    RUN_TEST(test_volume_rifiuta_out_null);
    return UNITY_END();
}
