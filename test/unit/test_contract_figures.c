/*
 * Suite contract per lo schema figure (nodo E04, coppia RED di E05).
 *
 * Contratto (A03, A04, A07, A08, A02 UC-07/08/14/15; figures.proto e
 * common.proto, package geometry.v1):
 *  - una figura valida (id presente, label non vuota entro GEO_FIGURE_LABEL_MAX,
 *    facce con vertex_ids che referenziano punti esistenti, colore opzionale)
 *    viene accettata e materializzata nel dominio: la figura è creata con la
 *    label (UC-07, C10), le facce sono aggiunte in ordine (UC-08, C12) e i
 *    colori di figura e faccia sono applicati (UC-14/15, C20);
 *  - la figura materializzata è persistita nel servizio: geo_figures_get
 *    sull'id assegnato ritrova lo stesso record (label, owner, facce ordinate,
 *    colori). È la verifica della coerenza del mapping nel dominio;
 *  - rifiuti al confine (un geo_status non GEO_OK, INVALID_ARGUMENT al filo,
 *    A07): label non valida (vuota, NULL, oltre il cap), figura senza il campo
 *    id (has_id == 0), colore con un canale fuori [0,255] (A08: la validazione
 *    dei uint32 del protobuf è dell'adapter), faccia degenere o fuori MVP
 *    (meno di 3 vertici, vertici duplicati, collineari, troppi vertici,
 *    troppe facce), faccia con riferimenti a punti inesistenti (UC-08) e
 *    payload NULL (fig, svc, points o out).
 *
 * I riferimenti a punti esistenti, i vertici duplicati e la collinearità sono
 * delegati a geo_figures_add_face (C12): l'adapter non duplica quei controlli,
 * li riusa e traduce l'esito nel contratto. I rifiuti di puro schema (id,
 * label, colori, cap dei vertici e delle facce) avvengono prima della
 * materializzazione: la figura non viene creata.
 *
 * Stato RED atteso con lo stub di E04 (geo_contract_figure_apply che
 * restituisce sempre GEO_ERR_INVALID_ARG): falliscono per asserzione i 3 test
 * di accettazione e mapping (Expected 0 Was 1), mentre passano già i 13 test
 * di rifiuto. E05 implementa l'adapter per portare a verde l'accettazione.
 *
 * Runner della suite: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2).
 */

#include "unity.h"
#include "geo_contract_figures.h"

#include <stddef.h>

void setUp(void);
void tearDown(void);

void setUp(void)
{
}

void tearDown(void)
{
}

/* Crea tre punti non collineari dell'owner dato nel registro pts e ne copia
 * gli id in v. Costruisce la base per una faccia valida (triangolo). */
static void crea_triangolo(geo_points *pts, geo_owner_id owner, uint64_t v[3])
{
    geo_point_record rec;

    geo_points_init(pts);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 0.0, 0.0, 0.0, &rec));
    v[0] = rec.id.value;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 1.0, 0.0, 0.0, &rec));
    v[1] = rec.id.value;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 0.0, 1.0, 0.0, &rec));
    v[2] = rec.id.value;
}

/* Crea tre punti collineari (0,0,0), (1,0,0), (2,0,0) dell'owner dato: base
 * per una faccia degenere per collinearità (A03, A06). */
static void crea_punti_collineari(geo_points *pts, geo_owner_id owner,
                                  uint64_t v[3])
{
    geo_point_record rec;

    geo_points_init(pts);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 0.0, 0.0, 0.0, &rec));
    v[0] = rec.id.value;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 1.0, 0.0, 0.0, &rec));
    v[1] = rec.id.value;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 2.0, 0.0, 0.0, &rec));
    v[2] = rec.id.value;
}

/* Figura "triangolo" valida: id presente (valore opaco, non vincolante: l'id
 * autoritativo lo assegna il server alla creazione), una faccia con i tre
 * vertici dati, nessun colore. Azzera la struct e riempie i campi. */
static void figura_triangolo_base(geo_contract_figure *fig, const uint64_t v[3])
{
    *fig = (geo_contract_figure){ 0 };
    fig->has_id = 1;
    fig->figure_id = 0;
    fig->label = "triangolo";
    fig->face_count = 1;
    fig->faces[0].vertex_count = 3;
    fig->faces[0].vertex_ids[0] = v[0];
    fig->faces[0].vertex_ids[1] = v[1];
    fig->faces[0].vertex_ids[2] = v[2];
    fig->faces[0].has_color = 0;
    fig->has_color = 0;
}

/* Una figura valida (id, label non vuota, faccia con vertici esistenti, colore
 * assente) è accettata e materializzata: la figura è creata con id assegnato,
 * label e owner; la faccia è aggiunta con l'ordine preservato; i colori restano
 * assenti (colore opzionale). Con lo stub fallisce su GEO_OK (Expected 0
 * Was 1). */
static void test_apply_accetta_figura_valida(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;
    geo_status st;

    crea_triangolo(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);

    st = geo_contract_figure_apply(&fig, &svc, &pts,
                                   (geo_owner_id){ .value = 7 }, &out);

    TEST_ASSERT_EQUAL(GEO_OK, st);
    TEST_ASSERT_NOT_EQUAL_UINT64(0, out.id.value);
    TEST_ASSERT_EQUAL_STRING("triangolo", out.label);
    TEST_ASSERT_EQUAL_UINT64(7, out.owner.value);
    TEST_ASSERT_EQUAL_UINT64(1, out.face_count);
    TEST_ASSERT_EQUAL_UINT64(3, out.faces[0].vertex_count);
    TEST_ASSERT_EQUAL_UINT64(v[0], out.faces[0].vertex_ids[0].value);
    TEST_ASSERT_EQUAL_UINT64(v[1], out.faces[0].vertex_ids[1].value);
    TEST_ASSERT_EQUAL_UINT64(v[2], out.faces[0].vertex_ids[2].value);
    TEST_ASSERT_FALSE(out.has_color);
    TEST_ASSERT_FALSE(out.faces[0].has_color);
}

/* Mapping nel dominio (coerenza con C10/C12): la figura materializzata è
 * persistita nel servizio. geo_figures_get sull'id assegnato ritrova lo stesso
 * record con label, owner e la faccia ordinata. Con lo stub fallisce già sul
 * primo TEST_ASSERT_EQUAL(GEO_OK). */
static void test_apply_persiste_figura_e_facce(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;
    geo_figure_record loaded;

    crea_triangolo(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_contract_figure_apply(&fig, &svc, &pts,
                                                (geo_owner_id){ .value = 7 },
                                                &out));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, out.id, &loaded));
    TEST_ASSERT_EQUAL_UINT64(out.id.value, loaded.id.value);
    TEST_ASSERT_EQUAL_STRING("triangolo", loaded.label);
    TEST_ASSERT_EQUAL_UINT64(7, loaded.owner.value);
    TEST_ASSERT_EQUAL_UINT64(1, loaded.face_count);
    TEST_ASSERT_EQUAL_UINT64(v[0], loaded.faces[0].vertex_ids[0].value);
    TEST_ASSERT_EQUAL_UINT64(v[1], loaded.faces[0].vertex_ids[1].value);
    TEST_ASSERT_EQUAL_UINT64(v[2], loaded.faces[0].vertex_ids[2].value);
}

/* Colori opzionali (A08): una figura con colore di figura e override di faccia
 * validi li materializza nel record: has_color true con i canali richiesti su
 * figura e faccia. I valori provano i limiti del range [0,255]: il bianco
 * (255,255,255) sul colore di figura e il nero (0,0,0) sull'override di faccia
 * (un Color presente e nero è distinto dal colore assente, A08). Con lo stub
 * fallisce su GEO_OK. */
static void test_apply_accetta_colori_figura_e_faccia(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;

    crea_triangolo(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);
    fig.has_color = 1;
    fig.color = (geo_contract_color){ 255, 255, 255 };
    fig.faces[0].has_color = 1;
    fig.faces[0].color = (geo_contract_color){ 0, 0, 0 };

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_contract_figure_apply(&fig, &svc, &pts,
                                                (geo_owner_id){ .value = 7 },
                                                &out));
    TEST_ASSERT_TRUE(out.has_color);
    TEST_ASSERT_EQUAL_UINT8(255, out.color.r);
    TEST_ASSERT_EQUAL_UINT8(255, out.color.g);
    TEST_ASSERT_EQUAL_UINT8(255, out.color.b);
    TEST_ASSERT_TRUE(out.faces[0].has_color);
    TEST_ASSERT_EQUAL_UINT8(0, out.faces[0].color.r);
    TEST_ASSERT_EQUAL_UINT8(0, out.faces[0].color.g);
    TEST_ASSERT_EQUAL_UINT8(0, out.faces[0].color.b);
}

/* Figura senza il campo id (has_id == 0): lo schema è invalido (A04), il
 * confine la rifiuta senza creare nulla (nessuna figura nel registro). */
static void test_apply_rifiuta_figura_senza_id(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;

    crea_triangolo(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);
    fig.has_id = 0;

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, &pts,
                                                    (geo_owner_id){ .value = 7 },
                                                    &out));
    TEST_ASSERT_EQUAL_UINT64(0, svc.count);
}

/* Label NULL: metadati non validi (UC-07), la figura non viene creata. */
static void test_apply_rifiuta_label_null(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;

    crea_triangolo(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);
    fig.label = NULL;

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, &pts,
                                                    (geo_owner_id){ .value = 7 },
                                                    &out));
    TEST_ASSERT_EQUAL_UINT64(0, svc.count);
}

/* Label vuota: in proto3 il campo string assente collassa su ""; la label
 * vuota è un metadato non valido (UC-07), la figura non viene creata. */
static void test_apply_rifiuta_label_vuota(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;

    crea_triangolo(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);
    fig.label = "";

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, &pts,
                                                    (geo_owner_id){ .value = 7 },
                                                    &out));
    TEST_ASSERT_EQUAL_UINT64(0, svc.count);
}

/* Label oltre GEO_FIGURE_LABEL_MAX: metadato fuori range (UC-07, dominio
 * GEO_FIGURE_LABEL_MAX), la figura non viene creata. */
static void test_apply_rifiuta_label_troppo_lunga(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;
    char label[GEO_FIGURE_LABEL_MAX + 2];
    size_t i;

    crea_triangolo(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    for (i = 0; i < sizeof(label) - 1; ++i) {
        label[i] = 'a';
    }
    label[sizeof(label) - 1] = '\0';

    figura_triangolo_base(&fig, v);
    fig.label = label;

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, &pts,
                                                    (geo_owner_id){ .value = 7 },
                                                    &out));
    TEST_ASSERT_EQUAL_UINT64(0, svc.count);
}

/* Colore di figura con un canale fuori [0,255]: validazione al confine (A08),
 * la figura non viene creata. Si prova il canale r; g e b seguono la stessa
 * regola. */
static void test_apply_rifiuta_colore_fuori_range_figura(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;

    crea_triangolo(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);
    fig.has_color = 1;
    fig.color = (geo_contract_color){ 256, 0, 0 };

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, &pts,
                                                    (geo_owner_id){ .value = 7 },
                                                    &out));
    TEST_ASSERT_EQUAL_UINT64(0, svc.count);
}

/* Override di faccia con un canale fuori [0,255]: validazione al confine
 * (A08), la figura non viene creata. Si prova il canale b. */
static void test_apply_rifiuta_colore_fuori_range_faccia(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;

    crea_triangolo(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);
    fig.faces[0].has_color = 1;
    fig.faces[0].color = (geo_contract_color){ 0, 0, 300 };

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, &pts,
                                                    (geo_owner_id){ .value = 7 },
                                                    &out));
    TEST_ASSERT_EQUAL_UINT64(0, svc.count);
}

/* Faccia con un riferimento a un punto mai creato (id 999 non nel registro):
 * rifiutata (UC-08), la validazione è delegata a geo_figures_add_face (C12). */
static void test_apply_rifiuta_vertici_inesistenti(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;

    crea_triangolo(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);
    fig.faces[0].vertex_ids[1] = 999;

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, &pts,
                                                    (geo_owner_id){ .value = 7 },
                                                    &out));
}

/* Faccia degenere: meno di 3 vertici viene rifiutata (A03). */
static void test_apply_rifiuta_meno_di_tre_vertici(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;

    crea_triangolo(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);
    fig.faces[0].vertex_count = 2;

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, &pts,
                                                    (geo_owner_id){ .value = 7 },
                                                    &out));
}

/* Faccia degenere: vertici duplicati nella stessa faccia viene rifiutata
 * (A03); la validazione è delegata a geo_figures_add_face (C12). */
static void test_apply_rifiuta_vertici_duplicati(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;

    crea_triangolo(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);
    fig.faces[0].vertex_ids[1] = v[0]; /* il punto p0 compare due volte */

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, &pts,
                                                    (geo_owner_id){ .value = 7 },
                                                    &out));
}

/* Faccia degenere: vertici collineari viene rifiutata (A03, A06 GEO_EPS);
 * la validazione è delegata a geo_figures_add_face (C12). */
static void test_apply_rifiuta_vertici_collineari(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;

    crea_punti_collineari(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, &pts,
                                                    (geo_owner_id){ .value = 7 },
                                                    &out));
}

/* Faccia con più di GEO_FACE_VERTEX_MAX vertici (fuori MVP) viene rifiutata.
 * Il count è fuori dal cap dello schema: l'adapter lo rifiuta prima di
 * materializzare (nessuna figura creata). */
static void test_apply_rifiuta_troppi_vertici_in_faccia(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[GEO_FACE_VERTEX_MAX];
    geo_contract_figure fig;
    geo_figure_record out;
    size_t i;

    geo_points_init(&pts);
    for (i = 0; i < GEO_FACE_VERTEX_MAX; ++i) {
        geo_point_record rec;
        TEST_ASSERT_EQUAL(GEO_OK,
                          geo_points_create(&pts, (geo_owner_id){ .value = 7 },
                                            (double)i, 0.0, 0.0, &rec));
        v[i] = rec.id.value;
    }

    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);
    fig.faces[0].vertex_count = GEO_FACE_VERTEX_MAX + 1;

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, &pts,
                                                    (geo_owner_id){ .value = 7 },
                                                    &out));
    TEST_ASSERT_EQUAL_UINT64(0, svc.count);
}

/* Più di GEO_FACES_PER_FIGURE_MAX facce (repeated Face oltre il cap MVP) viene
 * rifiutato. Il count è fuori dal cap dello schema: nessuna figura creata. */
static void test_apply_rifiuta_troppe_facce(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;
    size_t i;

    crea_triangolo(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);
    fig.face_count = GEO_FACES_PER_FIGURE_MAX + 1;
    for (i = 0; i < GEO_FACES_PER_FIGURE_MAX; ++i) {
        fig.faces[i] = fig.faces[0];
    }

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, &pts,
                                                    (geo_owner_id){ .value = 7 },
                                                    &out));
    TEST_ASSERT_EQUAL_UINT64(0, svc.count);
}

/* Payload NULL: ciascun puntatore NULL (fig, svc, points, out) viene rifiutato
 * con un geo_status non GEO_OK. */
static void test_apply_rifiuta_payload_null(void)
{
    geo_figures svc;
    geo_points pts;
    uint64_t v[3];
    geo_contract_figure fig;
    geo_figure_record out;

    crea_triangolo(&pts, (geo_owner_id){ .value = 1 }, v);
    geo_figures_init(&svc);
    figura_triangolo_base(&fig, v);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(NULL, &svc, &pts,
                                                    (geo_owner_id){ .value = 1 },
                                                    &out));
    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, NULL, &pts,
                                                    (geo_owner_id){ .value = 1 },
                                                    &out));
    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, NULL,
                                                    (geo_owner_id){ .value = 1 },
                                                    &out));
    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_figure_apply(&fig, &svc, &pts,
                                                    (geo_owner_id){ .value = 1 },
                                                    NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_apply_accetta_figura_valida);
    RUN_TEST(test_apply_persiste_figura_e_facce);
    RUN_TEST(test_apply_accetta_colori_figura_e_faccia);
    RUN_TEST(test_apply_rifiuta_figura_senza_id);
    RUN_TEST(test_apply_rifiuta_label_null);
    RUN_TEST(test_apply_rifiuta_label_vuota);
    RUN_TEST(test_apply_rifiuta_label_troppo_lunga);
    RUN_TEST(test_apply_rifiuta_colore_fuori_range_figura);
    RUN_TEST(test_apply_rifiuta_colore_fuori_range_faccia);
    RUN_TEST(test_apply_rifiuta_vertici_inesistenti);
    RUN_TEST(test_apply_rifiuta_meno_di_tre_vertici);
    RUN_TEST(test_apply_rifiuta_vertici_duplicati);
    RUN_TEST(test_apply_rifiuta_vertici_collineari);
    RUN_TEST(test_apply_rifiuta_troppi_vertici_in_faccia);
    RUN_TEST(test_apply_rifiuta_troppe_facce);
    RUN_TEST(test_apply_rifiuta_payload_null);
    return UNITY_END();
}
