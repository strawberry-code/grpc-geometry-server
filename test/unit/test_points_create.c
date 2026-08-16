/*
 * Suite unit per la creazione del punto come risorsa del servizio (nodo C03,
 * coppia RED di C04).
 *
 * Contratto (UC-03 da A02; A04, A06, A09): geo_points_create valida le
 * coordinate al confine (finite, come geo_point_create di C02), assegna al
 * punto un id opaco stabile non zero, lo registra nel servizio come risorsa
 * dell'utente owner e restituisce il record completo (id, coordinate, owner).
 * Rifiuta coordinate non finite e payload NULL (servizio o out) con un
 * geo_status non GEO_OK.
 *
 * "Persistito" al livello servizio: geo_points_get sull'id restituito deve
 * ritrovare lo stesso record (id, coordinate, owner) e rifiutare un id mai
 * creato. La persistenza reale è di competenza del ramo D (D01-D05); qui il
 * servizio tiene un registro in memoria minimo (GEO_POINTS_MAX), il punto di
 * aggancio per la porta repository.
 *
 * Stato RED atteso con lo stub di C03: falliscono per asserzione i test che
 * esigono id assegnato (test_create_assegna_id_e_coordinate,
 * test_create_id_unici) e punto persistito (test_create_persiste_punto),
 * mentre i test di rifiuto passano già (la validazione dei confini è delegata
 * a geo_point_create). C04 implementa assegnazione id e registrazione.
 *
 * Runner della suite: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2).
 */

#include "unity.h"
#include "geo_points.h"

#include <math.h>

void setUp(void);
void tearDown(void);

void setUp(void)
{
}

void tearDown(void)
{
}

/* Coordinate finite: la creazione assegna un id non zero, copia le coordinate
 * e registra l'owner richiesto. Con lo stub fallisce su id non assegnato. */
static void test_create_assegna_id_e_coordinate(void)
{
    geo_points svc;
    geo_point_record rec;
    geo_status st;

    geo_points_init(&svc);
    rec.id.value = 0;

    st = geo_points_create(&svc, (geo_owner_id){ .value = 42 },
                           1.5, -2.5, 3.25, &rec);

    TEST_ASSERT_EQUAL(GEO_OK, st);
    TEST_ASSERT_NOT_EQUAL_UINT64(0, rec.id.value);
    TEST_ASSERT_EQUAL_DOUBLE(1.5, rec.coords.x);
    TEST_ASSERT_EQUAL_DOUBLE(-2.5, rec.coords.y);
    TEST_ASSERT_EQUAL_DOUBLE(3.25, rec.coords.z);
    TEST_ASSERT_EQUAL_UINT64(42, rec.owner.value);
}

/* Due creazioni assegnano id diversi: l'id opaco è stabile e non riusato.
 * Con lo stub fallisce perché entrambi gli id restano 0. */
static void test_create_id_unici(void)
{
    geo_points svc;
    geo_point_record a;
    geo_point_record b;

    geo_points_init(&svc);

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(&svc, (geo_owner_id){ .value = 1 },
                                        0.0, 0.0, 0.0, &a));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(&svc, (geo_owner_id){ .value = 2 },
                                        1.0, 1.0, 1.0, &b));
    TEST_ASSERT_NOT_EQUAL_UINT64(a.id.value, b.id.value);
}

/* Il punto creato è persistito: geo_points_get sull'id ritrova lo stesso
 * record (id, coordinate, owner). Con lo stub fallisce perché la lettura non è
 * implementata. */
static void test_create_persiste_punto(void)
{
    geo_points svc;
    geo_point_record created;
    geo_point_record loaded;
    geo_status st;

    geo_points_init(&svc);

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(&svc, (geo_owner_id){ .value = 7 },
                                        2.0, -3.0, 4.0, &created));
    st = geo_points_get(&svc, created.id, &loaded);
    TEST_ASSERT_EQUAL(GEO_OK, st);
    TEST_ASSERT_EQUAL_UINT64(created.id.value, loaded.id.value);
    TEST_ASSERT_EQUAL_DOUBLE(2.0, loaded.coords.x);
    TEST_ASSERT_EQUAL_DOUBLE(-3.0, loaded.coords.y);
    TEST_ASSERT_EQUAL_DOUBLE(4.0, loaded.coords.z);
    TEST_ASSERT_EQUAL_UINT64(7, loaded.owner.value);
}

/* Un id mai creato non è nel registro: geo_points_get fallisce. */
static void test_get_rifiuta_id_mai_creato(void)
{
    geo_points svc;
    geo_point_record rec;

    geo_points_init(&svc);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_points_get(&svc,
                                         (geo_point_id){ .value = 999 },
                                         &rec));
}

/* Ownership (A09): il punto creato appartiene all'utente che lo richiede;
 * due utenti diversi ottengono ognuno la propria risorsa. */
static void test_create_ownership_utente_richiedente(void)
{
    geo_points svc;
    geo_point_record per_alice;
    geo_point_record per_bob;

    geo_points_init(&svc);

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(&svc, (geo_owner_id){ .value = 10 },
                                        1.0, 2.0, 3.0, &per_alice));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(&svc, (geo_owner_id){ .value = 20 },
                                        4.0, 5.0, 6.0, &per_bob));

    TEST_ASSERT_EQUAL_UINT64(10, per_alice.owner.value);
    TEST_ASSERT_EQUAL_UINT64(20, per_bob.owner.value);
}

/* Coordinate non finite: NaN su una qualunque coordinata viene rifiutato. */
static void test_create_rifiuta_nan(void)
{
    geo_points svc;
    geo_point_record rec;

    geo_points_init(&svc);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_points_create(&svc, (geo_owner_id){ .value = 1 },
                                            NAN, 0.0, 0.0, &rec));
    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_points_create(&svc, (geo_owner_id){ .value = 1 },
                                            0.0, NAN, 0.0, &rec));
    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_points_create(&svc, (geo_owner_id){ .value = 1 },
                                            0.0, 0.0, NAN, &rec));
}

/* Coordinate non finite: ±Infinito su una qualunque coordinata viene rifiutato. */
static void test_create_rifiuta_inf(void)
{
    geo_points svc;
    geo_point_record rec;

    geo_points_init(&svc);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_points_create(&svc, (geo_owner_id){ .value = 1 },
                                            INFINITY, 0.0, 0.0, &rec));
    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_points_create(&svc, (geo_owner_id){ .value = 1 },
                                            0.0, -INFINITY, 0.0, &rec));
    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_points_create(&svc, (geo_owner_id){ .value = 1 },
                                            0.0, 0.0, INFINITY, &rec));
}

/* Payload NULL: out NULL viene rifiutato. */
static void test_create_rifiuta_out_null(void)
{
    geo_points svc;

    geo_points_init(&svc);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_points_create(&svc, (geo_owner_id){ .value = 1 },
                                            1.0, 2.0, 3.0, NULL));
}

/* Payload NULL: servizio NULL viene rifiutato. */
static void test_create_rifiuta_servizio_null(void)
{
    geo_point_record rec;

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_points_create(NULL, (geo_owner_id){ .value = 1 },
                                            1.0, 2.0, 3.0, &rec));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_create_assegna_id_e_coordinate);
    RUN_TEST(test_create_id_unici);
    RUN_TEST(test_create_persiste_punto);
    RUN_TEST(test_get_rifiuta_id_mai_creato);
    RUN_TEST(test_create_ownership_utente_richiedente);
    RUN_TEST(test_create_rifiuta_nan);
    RUN_TEST(test_create_rifiuta_inf);
    RUN_TEST(test_create_rifiuta_out_null);
    RUN_TEST(test_create_rifiuta_servizio_null);
    return UNITY_END();
}
