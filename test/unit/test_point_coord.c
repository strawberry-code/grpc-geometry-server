/*
 * Suite unit per la validazione delle coordinate del punto 3D (nodo C01).
 *
 * Contratto (A06, STANDARD-C.md §4.3): geo_point_create accetta coordinate
 * finite e le copia nel punto; rifiuta coordinate non finite (NaN, ±Inf) al
 * confine di costruzione con un geo_status non GEO_OK (controllo isfinite).
 *
 * Fascia dichiarata |coordinata| <= 1e100 (A06): i casi limite della fascia
 * (1e100 e -1e100) sono coordinate finite e vanno accettate. La fascia è il
 * dominio dichiarato del calcolo, non un check aggiuntivo di costruzione: un
 * valore finito oltre la fascia resta accettato qui, e l'eventuale overflow
 * intermedio si rende visibile al confine di area/volume (C15-C18), non alla
 * costruzione del punto. Su errore lo stato di out non è specificato, quindi
 * non viene asserito.
 *
 * Runner della suite: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2).
 */

#include "unity.h"
#include "geo_point.h"

#include <math.h>

void setUp(void);
void tearDown(void);

void setUp(void)
{
}

void tearDown(void)
{
}

/* Una terna finita tipica viene accettata e copiata esattamente nel punto. */
static void test_accept_coordinate_finita_tipica(void)
{
    geo_point p = { 0.0, 0.0, 0.0 };

    geo_status st = geo_point_create(1.5, -2.5, 3.25, &p);

    TEST_ASSERT_EQUAL(GEO_OK, st);
    TEST_ASSERT_EQUAL_DOUBLE(1.5, p.x);
    TEST_ASSERT_EQUAL_DOUBLE(-2.5, p.y);
    TEST_ASSERT_EQUAL_DOUBLE(3.25, p.z);
}

/* Lo zero è finito e viene accettato. */
static void test_accept_zero(void)
{
    geo_point p = { 0.0, 0.0, 0.0 };

    TEST_ASSERT_EQUAL(GEO_OK, geo_point_create(0.0, 0.0, 0.0, &p));
}

/* I casi limite della fascia dichiarata |coordinata| <= 1e100 sono finiti. */
static void test_accept_confine_fascia(void)
{
    geo_point p = { 0.0, 0.0, 0.0 };

    TEST_ASSERT_EQUAL(GEO_OK, geo_point_create(1e100, 0.0, 0.0, &p));
    TEST_ASSERT_EQUAL(GEO_OK, geo_point_create(-1e100, 0.0, 0.0, &p));
    TEST_ASSERT_EQUAL(GEO_OK, geo_point_create(0.0, 1e100, 0.0, &p));
    TEST_ASSERT_EQUAL(GEO_OK, geo_point_create(0.0, 0.0, 1e100, &p));
    TEST_ASSERT_EQUAL(GEO_OK, geo_point_create(0.0, 0.0, -1e100, &p));
}

/* Un valore finito molto piccolo (vicino ai denormalizzati) è accettato. */
static void test_accept_valore_piccolo(void)
{
    geo_point p = { 0.0, 0.0, 0.0 };

    TEST_ASSERT_EQUAL(GEO_OK, geo_point_create(1e-300, -1e-300, 1e-300, &p));
}

/* NaN su una qualunque coordinata viene rifiutato. */
static void test_reject_nan(void)
{
    geo_point p = { 0.0, 0.0, 0.0 };

    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_point_create(NAN, 0.0, 0.0, &p));
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_point_create(0.0, NAN, 0.0, &p));
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_point_create(0.0, 0.0, NAN, &p));
}

/* +Infinito su una qualunque coordinata viene rifiutato. */
static void test_reject_pos_inf(void)
{
    geo_point p = { 0.0, 0.0, 0.0 };

    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_point_create(INFINITY, 0.0, 0.0, &p));
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_point_create(0.0, INFINITY, 0.0, &p));
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_point_create(0.0, 0.0, INFINITY, &p));
}

/* -Infinito su una qualunque coordinata viene rifiutato. */
static void test_reject_neg_inf(void)
{
    geo_point p = { 0.0, 0.0, 0.0 };

    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_point_create(-INFINITY, 0.0, 0.0, &p));
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_point_create(0.0, -INFINITY, 0.0, &p));
    TEST_ASSERT_NOT_EQUAL(GEO_OK, geo_point_create(0.0, 0.0, -INFINITY, &p));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_accept_coordinate_finita_tipica);
    RUN_TEST(test_accept_zero);
    RUN_TEST(test_accept_confine_fascia);
    RUN_TEST(test_accept_valore_piccolo);
    RUN_TEST(test_reject_nan);
    RUN_TEST(test_reject_pos_inf);
    RUN_TEST(test_reject_neg_inf);
    return UNITY_END();
}
