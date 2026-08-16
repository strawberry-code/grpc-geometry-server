/*
 * Suite unit per lo spostamento del punto come risorsa del servizio (nodo C05,
 * coppia RED di C06).
 *
 * Contratto (UC-04 da A02; A04, A06, A09): geo_points_move aggiorna in place le
 * coordinate della risorsa punto con l'id dato, preservando id e owner (A04,
 * spostamento in place, id immutabile), senza riconvalidare la topologia delle
 * figure referenzianti: la degenerazione emerge al calcolo (A04/P5.3 di A15).
 * Rifiuta coordinate non finite (A06, M1.1), l'id assente (A07, P1.1) e un
 * punto di un altro utente (A09: GEO_ERR_FOREIGN_OWNER nel dominio, collassato
 * su NOT_FOUND dal confine F12). L'ordine dei controlli è fisso (A09/M4.3,
 * anti-enumerazione): risoluzione e ownership prima della validazione di
 * dominio, poi la mutazione.
 *
 * "Spostato" al livello servizio: geo_points_get sull'id ritrova lo stesso id e
 * owner con le coordinate aggiornate; su errore il punto resta invariato
 * (fail-secure, X3 di A15). La persistenza reale è del ramo D (D01-D05).
 *
 * Stato RED atteso con lo stub di C05 (geo_points_move che restituisce sempre
 * GEO_ERR_INVALID_ARG, nessun percorso di successo): falliscono per asserzione i
 * test di accettazione (test_move_sposta_punto_aggiorna_coordinate, che esige
 * GEO_OK e le coordinate aggiornate), quello che esige GEO_ERR_NOT_FOUND (id
 * inesistente) e quelli che esigono GEO_ERR_FOREIGN_OWNER (punto altrui, anche
 * con coordinate non valide: l'ordine anti-enumerazione). I test di rifiuto
 * (coordinate non finite, svc NULL) passano già, perché lo stub non ha percorso
 * di successo e non tocca il registro. C06 implementa la logica.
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

/* Crea un punto per l'owner dato e ne copia l'id in out_id. Helper della suite. */
static void crea_punto(geo_points *svc, geo_owner_id owner,
                       double x, double y, double z, geo_point_id *out_id)
{
    geo_point_record rec;

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(svc, owner, x, y, z, &rec));
    *out_id = rec.id;
}

/* Coordinate finite: lo spostamento aggiorna in place le coordinate e preserva
 * id e owner (A04). geo_points_get ritrova le nuove coordinate. Un altro punto
 * del registro resta intatto (nessun side effect). Con lo stub fallisce su
 * GEO_OK: non esiste percorso di successo. */
static void test_move_sposta_punto_aggiorna_coordinate(void)
{
    geo_points svc;
    geo_point_id id;
    geo_point_id altro;
    geo_point_record loaded;

    geo_points_init(&svc);
    crea_punto(&svc, (geo_owner_id){ .value = 7 }, 1.0, 2.0, 3.0, &id);
    crea_punto(&svc, (geo_owner_id){ .value = 7 }, -1.0, 0.0, 5.0, &altro);

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_move(&svc, (geo_owner_id){ .value = 7 },
                                      id, 9.5, -8.25, 0.5));
    /* id e owner preservati, coordinate aggiornate (A04) */
    TEST_ASSERT_EQUAL(GEO_OK, geo_points_get(&svc, id, &loaded));
    TEST_ASSERT_EQUAL_UINT64(id.value, loaded.id.value);
    TEST_ASSERT_EQUAL_UINT64(7, loaded.owner.value);
    TEST_ASSERT_EQUAL_DOUBLE(9.5, loaded.coords.x);
    TEST_ASSERT_EQUAL_DOUBLE(-8.25, loaded.coords.y);
    TEST_ASSERT_EQUAL_DOUBLE(0.5, loaded.coords.z);
    /* l'altro punto resta intatto: nessun effetto collaterale */
    TEST_ASSERT_EQUAL(GEO_OK, geo_points_get(&svc, altro, &loaded));
    TEST_ASSERT_EQUAL_DOUBLE(-1.0, loaded.coords.x);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, loaded.coords.y);
    TEST_ASSERT_EQUAL_DOUBLE(5.0, loaded.coords.z);
}

/* Coordinate non finite (A06, M1.1): NaN e ±Infinito su ogni asse sono
 * rifiutati con GEO_ERR_INVALID_ARG e il punto resta invariato (fail-secure,
 * X3 di A15). Con lo stub questo test passa già: lo stub restituisce
 * INVALID_ARG senza toccare il registro; C06 deve garantire lo stato invariato
 * mentre implementa la validazione. */
static void test_move_rifiuta_coordinate_non_finite(void)
{
    geo_points svc;
    geo_point_id id;
    geo_point_record loaded;

    geo_points_init(&svc);
    crea_punto(&svc, (geo_owner_id){ .value = 7 }, 1.0, 2.0, 3.0, &id);

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_points_move(&svc, (geo_owner_id){ .value = 7 },
                                      id, NAN, 0.0, 0.0));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_points_move(&svc, (geo_owner_id){ .value = 7 },
                                      id, 0.0, NAN, 0.0));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_points_move(&svc, (geo_owner_id){ .value = 7 },
                                      id, 0.0, 0.0, NAN));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_points_move(&svc, (geo_owner_id){ .value = 7 },
                                      id, INFINITY, 0.0, 0.0));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_points_move(&svc, (geo_owner_id){ .value = 7 },
                                      id, 0.0, -INFINITY, 0.0));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_points_move(&svc, (geo_owner_id){ .value = 7 },
                                      id, 0.0, 0.0, INFINITY));

    /* stato invariato: id, owner e coordinate originali */
    TEST_ASSERT_EQUAL(GEO_OK, geo_points_get(&svc, id, &loaded));
    TEST_ASSERT_EQUAL_UINT64(id.value, loaded.id.value);
    TEST_ASSERT_EQUAL_UINT64(7, loaded.owner.value);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, loaded.coords.x);
    TEST_ASSERT_EQUAL_DOUBLE(2.0, loaded.coords.y);
    TEST_ASSERT_EQUAL_DOUBLE(3.0, loaded.coords.z);
}

/* Un id mai creato (999) non è nel registro: lo spostamento è rifiutato con
 * GEO_ERR_NOT_FOUND (A07, P1.1 di A15). Con lo stub fallisce: lo stub
 * restituisce il codice generico GEO_ERR_INVALID_ARG. */
static void test_move_rifiuta_id_inesistente(void)
{
    geo_points svc;

    geo_points_init(&svc);

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_points_move(&svc, (geo_owner_id){ .value = 7 },
                                      (geo_point_id){ .value = 999 },
                                      1.0, 2.0, 3.0));
}

/* Payload NULL: servizio NULL viene rifiutato. */
static void test_move_rifiuta_servizio_null(void)
{
    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_points_move(NULL, (geo_owner_id){ .value = 7 },
                                          (geo_point_id){ .value = 1 },
                                          1.0, 2.0, 3.0));
}

/* Ownership (A09): il punto è di owner 7, spostarlo come owner 8 è rifiutato
 * con GEO_ERR_FOREIGN_OWNER nel dominio (il confine F12 lo collassa su
 * NOT_FOUND, anti-enumerazione). Il punto altrui resta invariato (X3). Con lo
 * stub fallisce: lo stub restituisce INVALID_ARG invece di FOREIGN_OWNER. */
static void test_move_rifiuta_punto_altrui(void)
{
    geo_points svc;
    geo_point_id id;
    geo_point_record loaded;

    geo_points_init(&svc);
    crea_punto(&svc, (geo_owner_id){ .value = 7 }, 1.0, 2.0, 3.0, &id);

    TEST_ASSERT_EQUAL(GEO_ERR_FOREIGN_OWNER,
                      geo_points_move(&svc, (geo_owner_id){ .value = 8 },
                                      id, 9.0, 9.0, 9.0));
    /* stato invariato: il punto altrui non è toccato */
    TEST_ASSERT_EQUAL(GEO_OK, geo_points_get(&svc, id, &loaded));
    TEST_ASSERT_EQUAL_UINT64(7, loaded.owner.value);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, loaded.coords.x);
    TEST_ASSERT_EQUAL_DOUBLE(2.0, loaded.coords.y);
    TEST_ASSERT_EQUAL_DOUBLE(3.0, loaded.coords.z);
}

/* Ordine anti-enumerazione (A09/M4.3 di A15): risoluzione e ownership prima
 * della validazione di dominio. Un punto altrui con coordinate non valide
 * risponde come un punto altrui (FOREIGN_OWNER nel dominio), non come un input
 * non valido: al confine F12 collassa su NOT_FOUND, identico a un id
 * inesistente. Se C06 validasse le coordinate prima dell'ownership, questo test
 * fallirebbe con GEO_ERR_INVALID_ARG. Con lo stub fallisce: restituisce
 * INVALID_ARG invece di FOREIGN_OWNER. */
static void test_move_ordine_anti_enumerazione(void)
{
    geo_points svc;
    geo_point_id id;

    geo_points_init(&svc);
    crea_punto(&svc, (geo_owner_id){ .value = 7 }, 1.0, 2.0, 3.0, &id);

    TEST_ASSERT_EQUAL(GEO_ERR_FOREIGN_OWNER,
                      geo_points_move(&svc, (geo_owner_id){ .value = 8 },
                                      id, NAN, 0.0, 0.0));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_move_sposta_punto_aggiorna_coordinate);
    RUN_TEST(test_move_rifiuta_coordinate_non_finite);
    RUN_TEST(test_move_rifiuta_id_inesistente);
    RUN_TEST(test_move_rifiuta_servizio_null);
    RUN_TEST(test_move_rifiuta_punto_altrui);
    RUN_TEST(test_move_ordine_anti_enumerazione);
    return UNITY_END();
}
