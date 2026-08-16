/*
 * Suite contract per lo schema colori (nodo E06, coppia RED di E07).
 *
 * Contratto (A08, A07, E01; common.proto: Color r/g/b uint32):
 *  - un Color valido (ogni canale in [0,255]) viene accettato e mappato nel
 *    dominio (geo_color, uint8_t) applicandolo come colore di figura (UC-14) o
 *    come override di faccia (UC-15): has_color true e canali copiati, riletti
 *    con geo_figures_get;
 *  - i canali assenti in un Color presente collassano su 0 (regola proto3): 0 è
 *    un canale valido, quindi un Color {0,0,0} è il nero assegnato e resta
 *    distinto dal colore assente (has_color false);
 *  - la precedenza eff(fig,f) = f.has_color ? f.color : (fig.has_color ?
 *    fig.color : assente) di A08 è verificata sui dati persistiti dopo
 *    l'applicazione dell'adapter: il colore di faccia prevale sul colore di
 *    figura quando presente, il colore di figura è il default per le facce
 *    senza override, senza colori il colore effettivo è assente;
 *  - rifiuti al confine (un geo_status non GEO_OK, INVALID_ARGUMENT al filo,
 *    A07): un canale fuori [0,255] (es. 256; valori negativi non rappresentabili
 *    perché i canali sono uint32), color NULL o svc NULL. La validazione
 *    avviene prima della delega al dominio: un colore rifiutato non muta il
 *    registro (la figura resta senza colore);
 *  - delega a C20 per i rifiuti di dominio: figura inesistente e faccia
 *    inesistente (GEO_ERR_NOT_FOUND, A07/A08).
 *
 * Il protobuf non è ancora compilabile (protoc non installato: installazione a
 * B11, generazione a E14): la suite lavora sul mirror C del messaggio
 * (geo_contract_color in geo_contract_colors.h, che riusa geo_contract_figures.h)
 * contro lo stub in stub_contract_colors.c.
 *
 * Stato RED atteso con lo stub di E06 (gli adapter restituiscono sempre
 * GEO_ERR_INVALID_ARG): falliscono per asserzione i 5 test di accettazione che
 * esigono GEO_OK (Expected 0 Was 1), mentre passano già il test dello stato
 * assente iniziale e i 6 test di rifiuto. E07 implementa gli adapter per portare
 * a verde l'accettazione.
 *
 * Runner della suite: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2).
 */

#include "unity.h"
#include "geo_contract_colors.h"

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
 * persistiti dopo l'applicazione dell'adapter E07. */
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

/* Un Color valido applicato come colore di figura (UC-14): GEO_OK, has_color
 * true e i canali mappati nel geo_color del record. Con lo stub fallisce su
 * GEO_OK (Expected 0 Was 1). */
static void test_figura_mappa_colore_valido(void)
{
    geo_figures svc;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_contract_color c = { 255, 200, 100 };

    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "cubo", &fig));

    TEST_ASSERT_EQUAL(GEO_OK, geo_contract_set_figure_color(&c, &svc, fig.id));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_TRUE(loaded.has_color);
    assert_colore_uguale((geo_color){ 255, 200, 100 }, loaded.color);
}

/* Un Color {0,0,0} presente è il nero assegnato, distinto dal colore assente
 * (A08): has_color true e geo_color nero. È il caso limite dei canali assenti
 * in proto3, che collassano su 0 (0 è un canale valido). Con lo stub fallisce
 * su GEO_OK. */
static void test_figura_presente_nero_distinto_da_assente(void)
{
    geo_figures svc;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_contract_color nero = { 0, 0, 0 };

    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "cubo", &fig));

    TEST_ASSERT_EQUAL(GEO_OK, geo_contract_set_figure_color(&nero, &svc, fig.id));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_TRUE(loaded.has_color);
    assert_colore_uguale((geo_color){ 0, 0, 0 }, loaded.color);
}

/* Un Color valido applicato come override di faccia (UC-15): GEO_OK, la faccia
 * ha has_color true con i canali mappati. Con lo stub fallisce su GEO_OK. */
static void test_faccia_mappa_colore_valido(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_contract_color c = { 1, 2, 3 };

    crea_figura_con_faccia(&svc, &pts, (geo_owner_id){ .value = 7 }, &fig);

    TEST_ASSERT_EQUAL(GEO_OK, geo_contract_set_face_color(&c, &svc, fig.id, 0));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_TRUE(loaded.faces[0].has_color);
    assert_colore_uguale((geo_color){ 1, 2, 3 }, loaded.faces[0].color);
}

/* Precedenza (A08): con colore di figura e override di faccia entrambi
 * applicati via l'adapter, il colore effettivo della faccia è quello della
 * faccia (UC-15: prevale sul colore di figura). Con lo stub fallisce su GEO_OK
 * già sul primo test. */
static void test_precedenza_faccia_prevale(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_contract_color fig_c = { 10, 20, 30 };
    geo_contract_color face_c = { 200, 100, 50 };
    geo_color eff;

    crea_figura_con_faccia(&svc, &pts, (geo_owner_id){ .value = 7 }, &fig);

    TEST_ASSERT_EQUAL(GEO_OK, geo_contract_set_figure_color(&fig_c, &svc, fig.id));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_contract_set_face_color(&face_c, &svc, fig.id, 0));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_TRUE(eff_colore(&loaded, 0, &eff));
    assert_colore_uguale((geo_color){ 200, 100, 50 }, eff);
}

/* Precedenza (A08): solo colore di figura applicato via l'adapter, senza
 * override di faccia: il colore effettivo della faccia è quello di figura
 * (UC-14: default per le facce senza override). Con lo stub fallisce su GEO_OK. */
static void test_precedenza_figura_default(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_contract_color fig_c = { 7, 8, 9 };
    geo_color eff;

    crea_figura_con_faccia(&svc, &pts, (geo_owner_id){ .value = 7 }, &fig);

    TEST_ASSERT_EQUAL(GEO_OK, geo_contract_set_figure_color(&fig_c, &svc, fig.id));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_FALSE(loaded.faces[0].has_color); /* nessun override applicato */
    TEST_ASSERT_TRUE(eff_colore(&loaded, 0, &eff));
    assert_colore_uguale((geo_color){ 7, 8, 9 }, eff);
}

/* Senza colori applicati il colore effettivo è assente (A08: nessun default
 * cromatico). È lo stato iniziale di figura e faccia: passa anche con lo stub,
 * perché non chiama gli adapter. */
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

/* Canale fuori [0,255] (256 sul canale r): la validazione al confine dell'adapter
 * rifiuta (A08, A07) e non muta il registro: la figura resta senza colore. */
static void test_rifiuta_canale_fuori_range_figura(void)
{
    geo_figures svc;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_contract_color c = { 256, 0, 0 };

    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "cubo", &fig));

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_set_figure_color(&c, &svc, fig.id));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_FALSE(loaded.has_color);
}

/* Canale fuori [0,255] (256 sul canale b) su un override di faccia: rifiuto
 * senza mutare la faccia. */
static void test_rifiuta_canale_fuori_range_faccia(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_contract_color c = { 0, 0, 256 };

    crea_figura_con_faccia(&svc, &pts, (geo_owner_id){ .value = 7 }, &fig);

    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_set_face_color(&c, &svc, fig.id, 0));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&svc, fig.id, &loaded));
    TEST_ASSERT_FALSE(loaded.faces[0].has_color);
}

/* Payload NULL: color NULL viene rifiutato da entrambi gli adapter. */
static void test_rifiuta_colore_null(void)
{
    geo_figures svc;
    geo_figure_record fig;

    geo_figures_init(&svc);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "cubo", &fig));

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_set_figure_color(NULL, &svc, fig.id));
    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_set_face_color(NULL, &svc, fig.id, 0));
}

/* Payload NULL: svc NULL viene rifiutato da entrambi gli adapter. */
static void test_rifiuta_servizio_null(void)
{
    geo_contract_color c = { 1, 2, 3 };

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_set_figure_color(
                              &c, NULL, (geo_figure_id){ .value = 1 }));
    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_set_face_color(
                              &c, NULL, (geo_figure_id){ .value = 1 }, 0));
}

/* Delega a C20: figura inesistente (A07, mutazione per id) -> NOT_FOUND. */
static void test_rifiuta_figura_inesistente(void)
{
    geo_figures svc;
    geo_contract_color c = { 1, 2, 3 };

    geo_figures_init(&svc);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_contract_set_figure_color(
                              &c, &svc, (geo_figure_id){ .value = 999 }));
}

/* Delega a C20: faccia inesistente, indice oltre le facce della figura (A08) ->
 * NOT_FOUND. */
static void test_rifiuta_faccia_inesistente(void)
{
    geo_figures svc;
    geo_points pts;
    geo_figure_record fig;
    geo_contract_color c = { 1, 2, 3 };

    crea_figura_con_faccia(&svc, &pts, (geo_owner_id){ .value = 7 }, &fig);

    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_set_face_color(&c, &svc, fig.id, 1));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_figura_mappa_colore_valido);
    RUN_TEST(test_figura_presente_nero_distinto_da_assente);
    RUN_TEST(test_faccia_mappa_colore_valido);
    RUN_TEST(test_precedenza_faccia_prevale);
    RUN_TEST(test_precedenza_figura_default);
    RUN_TEST(test_entrambi_assenti_nessun_colore);
    RUN_TEST(test_rifiuta_canale_fuori_range_figura);
    RUN_TEST(test_rifiuta_canale_fuori_range_faccia);
    RUN_TEST(test_rifiuta_colore_null);
    RUN_TEST(test_rifiuta_servizio_null);
    RUN_TEST(test_rifiuta_figura_inesistente);
    RUN_TEST(test_rifiuta_faccia_inesistente);
    return UNITY_END();
}
