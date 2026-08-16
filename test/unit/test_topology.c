/*
 * Suite unit per la validazione topologica di una figura (nodo C13, coppia RED
 * di C14).
 *
 * Contratto (A03, A06, A07): geo_figures_validate_topology valida la topologia
 * della B-rep di una figura. Un solido (cubo, tetraedro) è valido se la mesh è
 * chiusa (ogni spigolo condiviso da esattamente due facce con orientamento
 * opposto) e orientata in modo coerente: classe GEO_TOPOLOGY_SOLID. Una figura
 * piana aperta (triangolo) è valida se aperta e non degenere: classe
 * GEO_TOPOLOGY_PLANAR_OPEN, volume non calcolabile per definizione.
 *
 * Rifiuta:
 *  - GEO_ERR_TOPOLOGY: spigolo condiviso da una sola faccia su una mesh non
 *    planare (bordo aperto, es. cubo senza una faccia), spigolo condiviso da
 *    più di due facce (non-manifold), orientamento incoerente fra facce
 *    adiacenti di una mesh chiusa;
 *  - GEO_ERR_DEGENERATE: figura vuota (zero facce), faccia con un triangolo di
 *    ventaglio di area zero (vertici collineari o coincidenti, A03/A06).
 *    add_face valida solo il primo triangolo di ventaglio, quindi una faccia
 *    degenere sui ventaglio successivi passa la costruzione e deve essere
 *    rifiutata qui;
 *  - GEO_ERR_INVALID_ARG: payload NULL e figura inesistente (coerente con
 *    geo_figures_get/add_face; il raffinement a GEO_ERR_NOT_FOUND è di A07).
 *
 * Stato RED atteso con lo stub di C13 (geo_figures_validate_topology che
 * fallisce sempre con GEO_ERR_INVALID_ARG): falliscono per asserzione i test
 * di accettazione (esigono GEO_OK e la classe) e quelli che esigono i codici
 * specifici GEO_ERR_TOPOLOGY/GEO_ERR_DEGENERATE; passano solo i test generici
 * di rifiuto. C14 implementa la logica.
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

/* Aggiunge una faccia triangolare, asserendo che la costruzione la accetta. */
static void aggiungi_faccia_tri(geo_figures *svc, geo_points *pts,
                                geo_figure_id fid, const geo_point_id v[3])
{
    geo_face face;

    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_add_face(svc, pts, fid, v, 3, &face));
}

/* Crea gli 8 vertici del cubo unitario, id in v[0..7]. Ordine: base z=0
 * (v0..v3 in senso antiorario da +z), poi i corrispondenti z=1 (v4..v7). */
static void cubo_punti(geo_points *pts, geo_owner_id owner,
                       geo_point_id v[8])
{
    geo_points_init(pts);
    crea_punto(pts, owner, 0.0, 0.0, 0.0, &v[0]);
    crea_punto(pts, owner, 1.0, 0.0, 0.0, &v[1]);
    crea_punto(pts, owner, 1.0, 1.0, 0.0, &v[2]);
    crea_punto(pts, owner, 0.0, 1.0, 0.0, &v[3]);
    crea_punto(pts, owner, 0.0, 0.0, 1.0, &v[4]);
    crea_punto(pts, owner, 1.0, 0.0, 1.0, &v[5]);
    crea_punto(pts, owner, 1.0, 1.0, 1.0, &v[6]);
    crea_punto(pts, owner, 0.0, 1.0, 1.0, &v[7]);
}

/* Aggiunge al cubo la faccia quadrata (v[a],v[b],v[c],v[d]), asserendo che la
 * costruzione la accetta. L'ordine dei vertici è l'orientamento (A03). */
static void cubo_faccia(geo_figures *svc, geo_points *pts, geo_figure_id fid,
                        geo_point_id v[8], int a, int b, int c, int d)
{
    geo_point_id q[4];
    geo_face face;

    q[0] = v[a];
    q[1] = v[b];
    q[2] = v[c];
    q[3] = v[d];
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_add_face(svc, pts, fid, q, 4, &face));
}

/* Costruisce il cubo chiuso di 6 facce quads orientate in modo coerente
 * (normali uscenti). È il riferimento di topologia valida del catalogo A03. */
static void costruisci_cubo(geo_figures *svc, geo_points *pts,
                            geo_owner_id owner, geo_figure_id *fid)
{
    geo_figure_record fig;
    geo_point_id v[8];

    cubo_punti(pts, owner, v);
    crea_figura(svc, owner, "cubo", &fig);
    *fid = fig.id;
    cubo_faccia(svc, pts, fig.id, v, 0, 3, 2, 1); /* base z=0, n=(0,0,-1) */
    cubo_faccia(svc, pts, fig.id, v, 4, 5, 6, 7); /* top  z=1, n=(0,0, 1) */
    cubo_faccia(svc, pts, fig.id, v, 0, 1, 5, 4); /* y=0,       n=(0,-1,0) */
    cubo_faccia(svc, pts, fig.id, v, 2, 3, 7, 6); /* y=1,       n=(0, 1,0) */
    cubo_faccia(svc, pts, fig.id, v, 0, 4, 7, 3); /* x=0,       n=(-1,0,0) */
    cubo_faccia(svc, pts, fig.id, v, 1, 2, 6, 5); /* x=1,       n=( 1,0,0) */
}

/* Il cubo chiuso e orientato è topologicamente valido (prerequisito del
 * volume, C15): GEO_OK con classe SOLID. Con lo stub fallisce su GEO_OK. */
static void test_topology_cubo_chiuso_orientato_valido(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_id fid;
    geo_topology_kind kind;

    costruisci_cubo(&svc, &pts, (geo_owner_id){ .value = 7 }, &fid);

    kind = (geo_topology_kind)0;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_validate_topology(&svc, &pts, fid, &kind));
    TEST_ASSERT_EQUAL(GEO_TOPOLOGY_SOLID, kind);
}

/* Il tetraedro di 4 facce triangolari orientate è un solido valido: GEO_OK con
 * classe SOLID. Secondo riferimento indipendente su facce triangolari (A03). */
static void test_topology_tetraedro_valido(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[4];
    geo_point_id tri[3];
    geo_topology_kind kind;

    geo_points_init(&pts);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 0.0, 0.0, &v[0]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 1.0, 0.0, 0.0, &v[1]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 1.0, 0.0, &v[2]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 0.0, 1.0, &v[3]);
    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "tetraedro", &fig);

    tri[0] = v[0]; tri[1] = v[2]; tri[2] = v[1]; /* base z=0, n=(0,0,-1) */
    aggiungi_faccia_tri(&svc, &pts, fig.id, tri);
    tri[0] = v[0]; tri[1] = v[1]; tri[2] = v[3]; /* y=0,       n=(0,-1,0) */
    aggiungi_faccia_tri(&svc, &pts, fig.id, tri);
    /* C14: faccia x=0 corretta da (v0,v2,v3), n=(1,0,0) entrante (il tetraedro
     * sta su x>0), a (v0,v3,v2), n=(-1,0,0) uscente: con l'ordine originale la
     * mesh risultava incoerente (spigoli percorsi nello stesso verso) e la
     * validazione topologica di A03 la rifiutava con GEO_ERR_TOPOLOGY. */
    tri[0] = v[0]; tri[1] = v[3]; tri[2] = v[2]; /* x=0,       n=(-1,0,0) */
    aggiungi_faccia_tri(&svc, &pts, fig.id, tri);
    tri[0] = v[1]; tri[1] = v[2]; tri[2] = v[3]; /* slant,     n=(1,1,1)  */
    aggiungi_faccia_tri(&svc, &pts, fig.id, tri);

    kind = (geo_topology_kind)0;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_validate_topology(&svc, &pts, fig.id, &kind));
    TEST_ASSERT_EQUAL(GEO_TOPOLOGY_SOLID, kind);
}

/* Il triangolo, figura piana aperta, è topologicamente valido (A03: una figura
 * piana è valida se aperta e non degenere) con classe PLANAR_OPEN: il volume
 * fallirà in C15 con VOLUME_NOT_COMPUTABLE, ma la topologia è OK. */
static void test_topology_triangolo_piano_aperto_valido(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[3];
    geo_topology_kind kind;

    geo_points_init(&pts);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 0.0, 0.0, &v[0]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 1.0, 0.0, 0.0, &v[1]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 1.0, 0.0, &v[2]);
    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "triangolo", &fig);
    aggiungi_faccia_tri(&svc, &pts, fig.id, v);

    kind = (geo_topology_kind)0;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_validate_topology(&svc, &pts, fig.id, &kind));
    TEST_ASSERT_EQUAL(GEO_TOPOLOGY_PLANAR_OPEN, kind);
}

/* Cubo senza la faccia top: i quattro spigoli del quadrato superiore restano
 * condivisi da una sola faccia (bordo aperto) e la mesh di 5 facce non è
 * planare: topologia non valida (A03, GEO_ERR_TOPOLOGY). */
static void test_topology_rifiuta_bordo_aperto(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[8];
    geo_topology_kind kind;

    cubo_punti(&pts, (geo_owner_id){ .value = 7 }, v);
    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "cubo aperto", &fig);
    cubo_faccia(&svc, &pts, fig.id, v, 0, 3, 2, 1); /* base */
    cubo_faccia(&svc, &pts, fig.id, v, 0, 1, 5, 4); /* y=0  */
    cubo_faccia(&svc, &pts, fig.id, v, 2, 3, 7, 6); /* y=1  */
    cubo_faccia(&svc, &pts, fig.id, v, 0, 4, 7, 3); /* x=0  */
    cubo_faccia(&svc, &pts, fig.id, v, 1, 2, 6, 5); /* x=1  */

    kind = (geo_topology_kind)0;
    TEST_ASSERT_EQUAL(GEO_ERR_TOPOLOGY,
                      geo_figures_validate_topology(&svc, &pts, fig.id, &kind));
}

/* Tre facce triangolari che condividono lo stesso spigolo AB: lo spigolo è
 * condiviso da tre facce, non-manifold (A03): topologia non valida. */
static void test_topology_rifiuta_spigolo_non_manifold(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[5];
    geo_point_id tri[3];
    geo_topology_kind kind;

    geo_points_init(&pts);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 0.0, 0.0, &v[0]); /* A */
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 1.0, 0.0, 0.0, &v[1]); /* B */
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 1.0, 0.0, &v[2]); /* C */
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 0.0, 1.0, &v[3]); /* D */
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, -1.0, 0.0, &v[4]); /* E */
    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "non-manifold", &fig);

    tri[0] = v[0]; tri[1] = v[1]; tri[2] = v[2];
    aggiungi_faccia_tri(&svc, &pts, fig.id, tri);
    tri[0] = v[0]; tri[1] = v[1]; tri[2] = v[3];
    aggiungi_faccia_tri(&svc, &pts, fig.id, tri);
    tri[0] = v[0]; tri[1] = v[1]; tri[2] = v[4];
    aggiungi_faccia_tri(&svc, &pts, fig.id, tri);

    kind = (geo_topology_kind)0;
    TEST_ASSERT_EQUAL(GEO_ERR_TOPOLOGY,
                      geo_figures_validate_topology(&svc, &pts, fig.id, &kind));
}

/* Cubo con la faccia frontale invertita: lo spigolo condiviso da base e front
 * viene percorso nello stesso verso da entrambe le facce, orientamento
 * incoerente (A03: il volume firmato sarebbe sbagliato): topologia non
 * valida. */
static void test_topology_rifiuta_orientamento_incoerente(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[8];
    geo_topology_kind kind;

    cubo_punti(&pts, (geo_owner_id){ .value = 7 }, v);
    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "cubo incoerente", &fig);
    cubo_faccia(&svc, &pts, fig.id, v, 0, 3, 2, 1); /* base */
    cubo_faccia(&svc, &pts, fig.id, v, 4, 5, 6, 7); /* top  */
    cubo_faccia(&svc, &pts, fig.id, v, 0, 4, 5, 1); /* front INVERTITA */
    cubo_faccia(&svc, &pts, fig.id, v, 2, 3, 7, 6); /* y=1  */
    cubo_faccia(&svc, &pts, fig.id, v, 0, 4, 7, 3); /* x=0  */
    cubo_faccia(&svc, &pts, fig.id, v, 1, 2, 6, 5); /* x=1  */

    kind = (geo_topology_kind)0;
    TEST_ASSERT_EQUAL(GEO_ERR_TOPOLOGY,
                      geo_figures_validate_topology(&svc, &pts, fig.id, &kind));
}

/* Una figura senza facce è vuota, degenere per A03: GEO_ERR_DEGENERATE. */
static void test_topology_rifiuta_figura_vuota(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_topology_kind kind;

    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "vuota", &fig);
    geo_points_init(&pts);

    kind = (geo_topology_kind)0;
    TEST_ASSERT_EQUAL(GEO_ERR_DEGENERATE,
                      geo_figures_validate_topology(&svc, &pts, fig.id, &kind));
}

/* Quad (v0,v1,v2,v3) con il secondo triangolo di ventaglio (v0,v2,v3)
 * collineare: add_face valida solo il primo triangolo, quindi la faccia passa
 * la costruzione; la validazione topologica deve rifiutarla come degenere
 * (A03/A06, GEO_ERR_DEGENERATE). */
static void test_topology_rifiuta_faccia_collineare(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[4];
    geo_point_id q[4];
    geo_topology_kind kind;
    geo_face face;

    geo_points_init(&pts);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 0.0, 0.0, &v[0]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 1.0, 0.0, 0.0, &v[1]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 1.0, 0.0, &v[2]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 2.0, 0.0, &v[3]);
    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "quad collineare", &fig);
    q[0] = v[0]; q[1] = v[1]; q[2] = v[2]; q[3] = v[3];
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_add_face(&svc, &pts, fig.id, q, 4, &face));

    kind = (geo_topology_kind)0;
    TEST_ASSERT_EQUAL(GEO_ERR_DEGENERATE,
                      geo_figures_validate_topology(&svc, &pts, fig.id, &kind));
}

/* Quad con v3 coincidente a v0 (id distinti, stesse coordinate): il triangolo
 * di ventaglio (v0,v2,v3) ha area zero, due punti coincidenti che producono
 * una faccia di area zero (A03): la validazione la rifiuta come degenere. */
static void test_topology_rifiuta_vertici_coincidenti(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_point_id v[4];
    geo_point_id q[4];
    geo_topology_kind kind;
    geo_face face;

    geo_points_init(&pts);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 0.0, 0.0, &v[0]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 1.0, 0.0, 0.0, &v[1]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 1.0, 0.0, &v[2]);
    crea_punto(&pts, (geo_owner_id){ .value = 7 }, 0.0, 0.0, 0.0, &v[3]);
    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "quad coincidente", &fig);
    q[0] = v[0]; q[1] = v[1]; q[2] = v[2]; q[3] = v[3];
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_add_face(&svc, &pts, fig.id, q, 4, &face));

    kind = (geo_topology_kind)0;
    TEST_ASSERT_EQUAL(GEO_ERR_DEGENERATE,
                      geo_figures_validate_topology(&svc, &pts, fig.id, &kind));
}

/* Figura mai creata (id 999): non è nel registro figure, rifiutata con
 * GEO_ERR_INVALID_ARG come geo_figures_get/add_face (il raffinement a
 * GEO_ERR_NOT_FOUND è di A07, non di questo nodo). */
static void test_topology_rifiuta_figura_inesistente(void)
{
    geo_figures svc;
    geo_points pts;
    geo_topology_kind kind;

    geo_points_init(&pts);
    geo_figures_init(&svc);

    kind = (geo_topology_kind)0;
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_figures_validate_topology(
                          &svc, &pts, (geo_figure_id){ .value = 999 }, &kind));
}

/* Payload NULL: servizio figure NULL viene rifiutato. */
static void test_topology_rifiuta_servizio_null(void)
{
    geo_points pts;
    geo_topology_kind kind;

    geo_points_init(&pts);

    kind = (geo_topology_kind)0;
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_figures_validate_topology(
                          NULL, &pts, (geo_figure_id){ .value = 1 }, &kind));
}

/* Payload NULL: servizio punti NULL viene rifiutato. */
static void test_topology_rifiuta_punti_null(void)
{
    geo_figures svc;
    geo_figure_record fig;
    geo_topology_kind kind;

    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "figura", &fig);

    kind = (geo_topology_kind)0;
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_figures_validate_topology(&svc, NULL, fig.id, &kind));
}

/* Payload NULL: out_kind NULL viene rifiutato. */
static void test_topology_rifiuta_out_kind_null(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;

    crea_figura(&svc, (geo_owner_id){ .value = 7 }, "figura", &fig);
    geo_points_init(&pts);

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_figures_validate_topology(&svc, &pts, fig.id, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_topology_cubo_chiuso_orientato_valido);
    RUN_TEST(test_topology_tetraedro_valido);
    RUN_TEST(test_topology_triangolo_piano_aperto_valido);
    RUN_TEST(test_topology_rifiuta_bordo_aperto);
    RUN_TEST(test_topology_rifiuta_spigolo_non_manifold);
    RUN_TEST(test_topology_rifiuta_orientamento_incoerente);
    RUN_TEST(test_topology_rifiuta_figura_vuota);
    RUN_TEST(test_topology_rifiuta_faccia_collineare);
    RUN_TEST(test_topology_rifiuta_vertici_coincidenti);
    RUN_TEST(test_topology_rifiuta_figura_inesistente);
    RUN_TEST(test_topology_rifiuta_servizio_null);
    RUN_TEST(test_topology_rifiuta_punti_null);
    RUN_TEST(test_topology_rifiuta_out_kind_null);
    return UNITY_END();
}
