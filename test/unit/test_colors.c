/*
 * Suite unit per la precedenza dei colori di figura e faccia (nodo C19, coppia
 * RED di C20).
 *
 * Contratto (UC-14/UC-15 da A02; A08, A07, A09): il colore è RGB a 3 byte
 * (geo_color r/g/b uint8 0-255) e vive come attributo di presentazione, fuori
 * dai calcoli geometrici. geo_figures_set_color assegna il colore di figura
 * (UC-14), default per le facce senza override; geo_figures_set_face_color
 * assegna l'override sulla singola faccia per indice (UC-15). Regola di
 * risoluzione del colore effettivo di una faccia (A08):
 *
 *   eff(fig, f) = f.has_color ? f.color : (fig.has_color ? fig.color : assente)
 *
 * "Persistito" al livello servizio: dopo l'assegnazione geo_figures_get sulla
 * figura deve ritrovare has_color/color sul record della figura e su ciascuna
 * faccia. La persistenza reale è del ramo D (D06/D07).
 *
 * Rifiuti (A07, A08): servizio NULL -> GEO_ERR_INVALID_ARG; figura inesistente
 * -> GEO_ERR_NOT_FOUND (A07: mutazioni per id); faccia inesistente, indice fuori
 * dall'array della figura -> GEO_ERR_NOT_FOUND (A08). Il formato colore non
 * valido (canale fuori da [0,255]) non è esprimibile nel dominio: i canali sono
 * uint8_t e il range è garantito per costruzione; la validazione dei uint32 del
 * protobuf vive al confine dell'adapter (E07), non in questa suite. Il controllo
 * che il chiamante possieda la figura è del confine gRPC (F12), non del dominio.
 *
 * Stato RED atteso con lo stub di C19 (le due mutazioni restituiscono GEO_OK
 * senza scrivere): falliscono per asserzione i test di successo (il colore non è
 * registrato) e i test di rifiuto (lo stub non distingue i percorsi di errore),
 * mentre passa il test dello stato iniziale assente (una figura e una faccia
 * senza colore assegnato non hanno colore). C20 implementa la logica.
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

/* Regola di risoluzione di A08 applicata al record: colore effettivo di una
 * faccia = colore della faccia se presente, altrimenti colore della figura se
 * presente, altrimenti assente. Restituisce 1 se un colore è presente, 0 se
 * assente. La regola è del contratto (A08): la suite la verifica sui dati
 * persistiti, l'adapter E07 la riapplica al confine. */
static int eff_colore(const geo_figure_record *fig, size_t face_index,
                      geo_color *out)
{
    if (fig->faces[face_index].has_color) {
        *out = fig->faces[face_index].color;
        return 1;
    }
    if (fig->has_color) {
        *out = fig->color;
        return 1;
    }
    return 0;
}

/* Asserisce l'uguaglianza di due geo_color canale per canale. */
static void assert_colore_uguale(geo_color expected, geo_color actual)
{
    TEST_ASSERT_EQUAL_UINT8(expected.r, actual.r);
    TEST_ASSERT_EQUAL_UINT8(expected.g, actual.g);
    TEST_ASSERT_EQUAL_UINT8(expected.b, actual.b);
}

/* Crea una figura "triangolo" con una faccia valida (tre punti non collineari
 * dell'owner dato). Popola svc, pts e fig. */
static void crea_figura_con_faccia(geo_figures *svc, geo_points *pts,
                                   geo_owner_id owner, geo_figure_record *fig)
{
    geo_point_id v[3];
    geo_point_record rec;
    geo_face face;

    geo_points_init(pts);
    geo_figures_init(svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 0.0, 0.0, 0.0, &rec));
    v[0] = rec.id;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 1.0, 0.0, 0.0, &rec));
    v[1] = rec.id;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 0.0, 1.0, 0.0, &rec));
    v[2] = rec.id;
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_create(svc, owner, "triangolo", fig));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_add_face(svc, pts, fig->id, v, 3, &face));
}

/* Crea una figura con tre facce che condividono lo stesso triangolo (A04:
 * condivisione entro lo stesso proprietario). Popola svc, pts e fig. */
static void crea_figura_con_tre_facce(geo_figures *svc, geo_points *pts,
                                      geo_owner_id owner,
                                      geo_figure_record *fig)
{
    geo_point_id v[3];
    geo_point_record rec;
    geo_face face;
    size_t i;

    geo_points_init(pts);
    geo_figures_init(svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 0.0, 0.0, 0.0, &rec));
    v[0] = rec.id;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 1.0, 0.0, 0.0, &rec));
    v[1] = rec.id;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(pts, owner, 0.0, 1.0, 0.0, &rec));
    v[2] = rec.id;
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_create(svc, owner, "figura", fig));
    for (i = 0; i < 3; ++i) {
        TEST_ASSERT_EQUAL(GEO_OK,
                          geo_figures_add_face(svc, pts, fig->id, v, 3, &face));
    }
}

/* Colore di figura assegnato (UC-14): geo_figures_set_color registra
 * has_color/color sul record, visibile con geo_figures_get. Con lo stub fallisce
 * su has_color non registrato. */
static void test_set_figura_assegna_colore(void)
{
    geo_figures svc;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_color c = { .r = 10, .g = 20, .b = 30 };

    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "cubo", &fig));

    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_set_color(&svc, fig.id, c));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_TRUE(loaded.has_color);
    assert_colore_uguale(c, loaded.color);
}

/* Una seconda assegnazione sostituisce la prima: il colore di figura è una
 * mutazione, non un append. */
static void test_set_figura_aggiorna_colore(void)
{
    geo_figures svc;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_color prima = { .r = 1, .g = 2, .b = 3 };
    geo_color dopo = { .r = 9, .g = 8, .b = 7 };

    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "cubo", &fig));

    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_set_color(&svc, fig.id, prima));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_set_color(&svc, fig.id, dopo));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_TRUE(loaded.has_color);
    assert_colore_uguale(dopo, loaded.color);
}

/* UC-15: il colore di faccia prevale sul colore di figura quando entrambi sono
 * presenti (eff = colore della faccia). */
static void test_faccia_override_prevale_su_figura(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_color fig_c = { .r = 10, .g = 20, .b = 30 };
    geo_color face_c = { .r = 200, .g = 100, .b = 50 };
    geo_color eff;

    crea_figura_con_faccia(&svc, &pts, (geo_owner_id){ .value = 7 }, &fig);

    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_set_color(&svc, fig.id, fig_c));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_set_face_color(&svc, fig.id, 0, face_c));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_TRUE(eff_colore(&loaded, 0, &eff));
    assert_colore_uguale(face_c, eff);
}

/* Figura senza colore, faccia con colore: prevale la faccia (A08: il default di
 * figura è assente, non un valore convenzionale). */
static void test_faccia_prevale_senza_colore_figura(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_color face_c = { .r = 1, .g = 2, .b = 3 };
    geo_color eff;

    crea_figura_con_faccia(&svc, &pts, (geo_owner_id){ .value = 7 }, &fig);

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_set_face_color(&svc, fig.id, 0, face_c));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_FALSE(loaded.has_color); /* la figura resta senza colore */
    TEST_ASSERT_TRUE(eff_colore(&loaded, 0, &eff));
    assert_colore_uguale(face_c, eff);
}

/* Figura con colore, faccia senza: prevale la figura, che è il default per le
 * facce senza override (UC-14). */
static void test_figura_default_senza_colore_faccia(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_color fig_c = { .r = 7, .g = 8, .b = 9 };
    geo_color eff;

    crea_figura_con_faccia(&svc, &pts, (geo_owner_id){ .value = 7 }, &fig);

    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_set_color(&svc, fig.id, fig_c));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_FALSE(loaded.faces[0].has_color); /* la faccia resta senza override */
    TEST_ASSERT_TRUE(eff_colore(&loaded, 0, &eff));
    assert_colore_uguale(fig_c, eff);
}

/* Entrambi assenti: nessun colore (stato "assente", non un default cromatico).
 * È lo stato iniziale di figura e faccia: passa anche con lo stub. */
static void test_entrambi_assenti_nessun_colore(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_color eff;

    crea_figura_con_faccia(&svc, &pts, (geo_owner_id){ .value = 7 }, &fig);

    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_FALSE(loaded.has_color);
    TEST_ASSERT_FALSE(loaded.faces[0].has_color);
    TEST_ASSERT_FALSE(eff_colore(&loaded, 0, &eff));
}

/* Più facce, ciascuna con il proprio override: la risoluzione è per faccia. Le
 * facce 0 e 1 portano colori indipendenti, la faccia 2 ricade sul default di
 * figura (A08). */
static void test_piu_facce_override_indipendenti(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_color fig_c = { .r = 10, .g = 20, .b = 30 };
    geo_color f0_c = { .r = 1, .g = 0, .b = 0 };
    geo_color f1_c = { .r = 0, .g = 1, .b = 0 };
    geo_color eff;

    crea_figura_con_tre_facce(&svc, &pts, (geo_owner_id){ .value = 7 }, &fig);

    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_set_color(&svc, fig.id, fig_c));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_set_face_color(&svc, fig.id, 0, f0_c));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_set_face_color(&svc, fig.id, 1, f1_c));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));

    TEST_ASSERT_TRUE(eff_colore(&loaded, 0, &eff));
    assert_colore_uguale(f0_c, eff);
    TEST_ASSERT_TRUE(eff_colore(&loaded, 1, &eff));
    assert_colore_uguale(f1_c, eff);
    TEST_ASSERT_TRUE(eff_colore(&loaded, 2, &eff));
    assert_colore_uguale(fig_c, eff);
}

/* Mutazione per id su una figura mai creata: GEO_ERR_NOT_FOUND (A07). */
static void test_set_figura_inesistente(void)
{
    geo_figures svc;
    geo_color c = { .r = 1, .g = 2, .b = 3 };

    geo_figures_init(&svc);

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_figures_set_color(&svc,
                                            (geo_figure_id){ .value = 999 }, c));
}

/* Override di faccia su una figura mai creata: GEO_ERR_NOT_FOUND (A07). */
static void test_set_face_figura_inesistente(void)
{
    geo_figures svc;
    geo_color c = { .r = 1, .g = 2, .b = 3 };

    geo_figures_init(&svc);

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_figures_set_face_color(&svc,
                                                 (geo_figure_id){ .value = 999 },
                                                 0, c));
}

/* Faccia inesistente: l'indice non riferisce una faccia dell'array della figura
 * (la figura ha una sola faccia, indice 0). GEO_ERR_NOT_FOUND (A08). */
static void test_set_face_su_faccia_inesistente(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_color c = { .r = 1, .g = 2, .b = 3 };

    crea_figura_con_faccia(&svc, &pts, (geo_owner_id){ .value = 7 }, &fig);

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_figures_set_face_color(&svc, fig.id, 1, c));
}

/* Payload NULL: servizio NULL viene rifiutato (GEO_ERR_INVALID_ARG). */
static void test_set_color_servizio_null(void)
{
    geo_color c = { .r = 1, .g = 2, .b = 3 };

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_figures_set_color(NULL,
                                            (geo_figure_id){ .value = 1 }, c));
}

/* Payload NULL: servizio NULL viene rifiutato (GEO_ERR_INVALID_ARG). */
static void test_set_face_color_servizio_null(void)
{
    geo_color c = { .r = 1, .g = 2, .b = 3 };

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_figures_set_face_color(NULL,
                                                 (geo_figure_id){ .value = 1 },
                                                 0, c));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_set_figura_assegna_colore);
    RUN_TEST(test_set_figura_aggiorna_colore);
    RUN_TEST(test_faccia_override_prevale_su_figura);
    RUN_TEST(test_faccia_prevale_senza_colore_figura);
    RUN_TEST(test_figura_default_senza_colore_faccia);
    RUN_TEST(test_entrambi_assenti_nessun_colore);
    RUN_TEST(test_piu_facce_override_indipendenti);
    RUN_TEST(test_set_figura_inesistente);
    RUN_TEST(test_set_face_figura_inesistente);
    RUN_TEST(test_set_face_su_faccia_inesistente);
    RUN_TEST(test_set_color_servizio_null);
    RUN_TEST(test_set_face_color_servizio_null);
    return UNITY_END();
}
