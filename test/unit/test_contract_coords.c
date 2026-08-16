/*
 * Suite contract per lo schema coordinate (nodo E02, coppia RED di E03).
 *
 * Contratto (A06, A07, E01; points.proto: Coordinates con x/y/z double):
 *  - coordinate valide e finite (incluse le fasce limite 1e100) vengono
 *    accettate e mappate nel dominio (geo_point) con copia esatta;
 *  - coordinate non finite (NaN, ±Inf) su ogni asse vengono rifiutate al
 *    confine con un geo_status non GEO_OK (INVALID_ARGUMENT al filo, A07);
 *  - coordinate mancanti sul filo (CreatePointRequest senza il message field
 *    coords, present == 0) vengono rifiutate; in proto3 un singolo asse omesso
 *    invece NON è distinguibile da 0.0 (nessuna presenza sugli scalar), quindi
 *    lo zero è una coordinata valida e va accettato (E02);
 *  - payload NULL (coords o out) viene rifiutato.
 *
 * Il dominio (geo_point_create, C02) già valida isfinite e copia: l'adapter che
 * E03 implementa deve riusare quel confine e aggiungere il rifiuto del messaggio
 * assente, che il dominio non conosce (nel dominio si passano tre double, non un
 * messaggio con presenza).
 *
 * Stato RED atteso con lo stub di E02 (geo_contract_coords_to_point che
 * restituisce sempre GEO_ERR_INVALID_ARG): falliscono per asserzione i 4 test di
 * accettazione (tipica, zero, confine fascia, valore piccolo), mentre passano già
 * i 6 test di rifiuto (mancante, NaN, ±Inf, payload NULL). E03 implementa
 * l'adapter per portare a verde l'accettazione.
 *
 * Runner della suite: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2).
 */

#include "unity.h"
#include "geo_contract_coords.h"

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

/* Coordinate finite tipiche: accettate e copiate esattamente nel geo_point.
 * Con lo stub fallisce perché restituisce GEO_ERR_INVALID_ARG. */
static void test_accept_coordinate_finita_tipica(void)
{
    geo_contract_coords c = { 1, 1.5, -2.5, 3.25 };
    geo_point p = { 0.0, 0.0, 0.0 };

    geo_status st = geo_contract_coords_to_point(&c, &p);

    TEST_ASSERT_EQUAL(GEO_OK, st);
    TEST_ASSERT_EQUAL_DOUBLE(1.5, p.x);
    TEST_ASSERT_EQUAL_DOUBLE(-2.5, p.y);
    TEST_ASSERT_EQUAL_DOUBLE(3.25, p.z);
}

/* Lo zero è finito e viene accettato. In proto3 è anche ciò che un asse omesso
 * diventa (nessuna presenza sugli scalar double): "asse mancante" collassa su
 * 0.0 e non è un errore di schema (E02). */
static void test_accept_zero(void)
{
    geo_contract_coords c = { 1, 0.0, 0.0, 0.0 };
    geo_point p = { 0.0, 0.0, 0.0 };

    TEST_ASSERT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, &p));
}

/* I casi limite della fascia dichiarata |coordinata| <= 1e100 sono finiti e
 * vanno accettati (A06: la fascia è il dominio del calcolo, non un check di
 * costruzione; un valore finito oltre la fascia resta accettato e l'eventuale
 * overflow intermedio emerge al confine di area/volume, C15-C18). */
static void test_accept_confine_fascia(void)
{
    const double limite = 1e100;
    const double casi[][3] = {
        {  limite, 0.0, 0.0 },
        { -limite, 0.0, 0.0 },
        { 0.0,  limite, 0.0 },
        { 0.0, -limite, 0.0 },
        { 0.0, 0.0,  limite },
        { 0.0, 0.0, -limite },
    };
    size_t i;

    for (i = 0; i < sizeof(casi) / sizeof(casi[0]); ++i) {
        geo_contract_coords c = { 1, casi[i][0], casi[i][1], casi[i][2] };
        geo_point p = { 0.0, 0.0, 0.0 };
        TEST_ASSERT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, &p));
    }
}

/* Un valore finito molto piccolo (vicino ai denormalizzati) è accettato. */
static void test_accept_valore_piccolo(void)
{
    geo_contract_coords c = { 1, 1e-300, -1e-300, 1e-300 };
    geo_point p = { 0.0, 0.0, 0.0 };

    TEST_ASSERT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, &p));
}

/* Coordinate mancanti sul filo (present == 0): la CreatePointRequest non ha il
 * message field coords; il confine lo rifiuta (INVALID_ARGUMENT, A07). Questo
 * è il caso che il dominio da solo non conosce e che E03 deve aggiungere
 * all'adapter. */
static void test_reject_coordinate_mancante(void)
{
    geo_contract_coords c = { 0, 1.0, 2.0, 3.0 };
    geo_point p = { 0.0, 0.0, 0.0 };

    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, &p));
}

/* NaN su una qualunque coordinata viene rifiutato. */
static void test_reject_nan(void)
{
    geo_contract_coords c = { 1, 0.0, 0.0, 0.0 };
    geo_point p = { 0.0, 0.0, 0.0 };

    c.x = NAN;
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, &p));
    c.x = 0.0;
    c.y = NAN;
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, &p));
    c.y = 0.0;
    c.z = NAN;
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, &p));
}

/* +Infinito su una qualunque coordinata viene rifiutato. */
static void test_reject_pos_inf(void)
{
    geo_contract_coords c = { 1, 0.0, 0.0, 0.0 };
    geo_point p = { 0.0, 0.0, 0.0 };

    c.x = INFINITY;
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, &p));
    c.x = 0.0;
    c.y = INFINITY;
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, &p));
    c.y = 0.0;
    c.z = INFINITY;
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, &p));
}

/* -Infinito su una qualunque coordinata viene rifiutato. */
static void test_reject_neg_inf(void)
{
    geo_contract_coords c = { 1, 0.0, 0.0, 0.0 };
    geo_point p = { 0.0, 0.0, 0.0 };

    c.x = -INFINITY;
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, &p));
    c.x = 0.0;
    c.y = -INFINITY;
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, &p));
    c.y = 0.0;
    c.z = -INFINITY;
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, &p));
}

/* Payload NULL: coords NULL viene rifiutato. */
static void test_reject_coords_null(void)
{
    geo_point p = { 0.0, 0.0, 0.0 };

    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_coords_to_point(NULL, &p));
}

/* Payload NULL: out NULL viene rifiutato. */
static void test_reject_out_null(void)
{
    geo_contract_coords c = { 1, 1.0, 2.0, 3.0 };

    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_contract_coords_to_point(&c, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_accept_coordinate_finita_tipica);
    RUN_TEST(test_accept_zero);
    RUN_TEST(test_accept_confine_fascia);
    RUN_TEST(test_accept_valore_piccolo);
    RUN_TEST(test_reject_coordinate_mancante);
    RUN_TEST(test_reject_nan);
    RUN_TEST(test_reject_pos_inf);
    RUN_TEST(test_reject_neg_inf);
    RUN_TEST(test_reject_coords_null);
    RUN_TEST(test_reject_out_null);
    return UNITY_END();
}
