/*
 * Suite unit per la rimozione del punto come risorsa del servizio (nodo C07,
 * coppia RED di C08).
 *
 * Contratto (UC-05 da A02; A04, A07, A09): geo_points_delete rimuove dal
 * registro la risorsa punto con l'id dato, solo se il punto non è referenziato
 * da alcuna faccia di alcuna figura del registro figures (A04, rimozione
 * protetta). Un punto referenziato è rifiutato senza effetti collaterali: il
 * punto resta nel registro e le figure che lo referenziano restano intatte
 * (A04). L'id assente è rifiutato con GEO_ERR_NOT_FOUND (A07: mutazione per id,
 * come geo_figures_set_color). Payload NULL (servizio punti o servizio figure)
 * rifiutato con GEO_ERR_INVALID_ARG. Su successo il punto non è più ritrovabile:
 * geo_points_get sull'id rimosso restituisce GEO_ERR_NOT_FOUND (A07: id non
 * presente nel registro).
 *
 * "Rimosso" al livello servizio: l'id non è più nel registro in memoria; gli
 * altri punti restano. La persistenza reale è del ramo D (D01-D05).
 *
 * Stato RED atteso con lo stub di C07 (geo_points_delete che restituisce sempre
 * GEO_ERR_INVALID_ARG, nessun percorso di successo): falliscono per asserzione
 * i test di accettazione (test_delete_rimuove_punto_non_referenziato, che
 * esige GEO_OK, e test_delete_rifiuta_id_inesistente, che esige
 * GEO_ERR_NOT_FOUND invece del codice generico dello stub), mentre i test di
 * rifiuto (punto referenziato, payload NULL) passano già, perché lo stub non ha
 * percorso di successo e non tocca il registro. C08 implementa la logica.
 *
 * Fuori perimetro (F12): il controllo che il chiamante possieda il punto è del
 * confine gRPC, non del dominio.
 *
 * Runner della suite: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2).
 */

#include "unity.h"
#include "geo_points.h"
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
 * copia gli id in v (base per una faccia valida, stesso helper di C11). */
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

/* Un punto non referenziato da alcuna faccia è rimosso: GEO_OK e l'id non è
 * più ritrovabile (geo_points_get restituisce GEO_ERR_NOT_FOUND, A07). Gli
 * altri punti del registro restano intatti (rimozione chirurgica, senza
 * effetti collaterali). Con lo stub fallisce su GEO_OK: non esiste percorso di
 * successo. */
static void test_delete_rimuove_punto_non_referenziato(void)
{
    geo_points svc;
    geo_figures figs;
    geo_point_record rec;
    geo_point_record residuo;
    geo_point_id target;

    geo_points_init(&svc);
    geo_figures_init(&figs);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(&svc, (geo_owner_id){ .value = 7 },
                                        1.0, 2.0, 3.0, &rec));
    target = rec.id;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_create(&svc, (geo_owner_id){ .value = 7 },
                                        -1.0, 0.0, 5.0, &residuo));

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_delete(&svc, &figs, target));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_points_get(&svc, target, &rec));
    /* il punto non target resta nel registro: nessun effetto collaterale */
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_points_get(&svc, residuo.id, &residuo));
}

/* Un punto referenziato da una faccia di una figura è rifiutato (A04,
 * rimozione protetta). L'errore è di dominio: il test non ne fissa il codice
 * specifico (GEO_ERR_NOT_FOUND sarebbe semanticamente sbagliato, il punto
 * esiste; A07 non ha un codice "in uso" nel catalogo, quindi C08 usa il codice
 * generico GEO_ERR_INVALID_ARG di STANDARD-C.md §4.3), ma ne verifica lo stato:
 * il punto resta nel registro e la figura resta intatta con la sua faccia
 * (A04, nessun effetto collaterale). Con lo stub il test passa già: è C08 a
 * dover garantire che il rifiuto non rimuova nulla. */
static void test_delete_punto_referenziato_rifiutato(void)
{
    geo_points pts;
    geo_figures figs;
    geo_figure_record fig;
    geo_figure_record loaded;
    geo_point_id v[3];
    geo_point_record rec;
    geo_face face;

    crea_triangolo_owner(&pts, (geo_owner_id){ .value = 7 }, v);
    geo_figures_init(&figs);
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&figs, (geo_owner_id){ .value = 7 },
                                         "triangolo", &fig));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_add_face(&figs, &pts, fig.id, v, 3, &face));

    /* il vertice v[1] è referenziato dalla faccia: rifiutato */
    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_points_delete(&pts, &figs, v[1]));
    /* il punto resta nel registro: nessun effetto collaterale */
    TEST_ASSERT_EQUAL(GEO_OK, geo_points_get(&pts, v[1], &rec));
    TEST_ASSERT_EQUAL_UINT64(v[1].value, rec.id.value);
    /* la figura resta intatta con la sua faccia: nessun effetto sulle figure */
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&figs, fig.id, &loaded));
    TEST_ASSERT_EQUAL_UINT64(1, loaded.face_count);
    TEST_ASSERT_EQUAL_UINT64(3, loaded.faces[0].vertex_count);
    TEST_ASSERT_EQUAL_UINT64(v[1].value, loaded.faces[0].vertex_ids[1].value);
}

/* Un id mai creato (999) non è nel registro: la rimozione è rifiutata con
 * GEO_ERR_NOT_FOUND (A07: mutazione per id, come geo_figures_set_color). Con
 * lo stub fallisce: lo stub restituisce il codice generico GEO_ERR_INVALID_ARG. */
static void test_delete_rifiuta_id_inesistente(void)
{
    geo_points svc;
    geo_figures figs;

    geo_points_init(&svc);
    geo_figures_init(&figs);

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_points_delete(&svc, &figs,
                                        (geo_point_id){ .value = 999 }));
}

/* Payload NULL: servizio punti NULL viene rifiutato. */
static void test_delete_rifiuta_servizio_null(void)
{
    geo_figures figs;

    geo_figures_init(&figs);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_points_delete(NULL, &figs,
                                            (geo_point_id){ .value = 1 }));
}

/* Payload NULL: servizio figure NULL viene rifiutato: la firma richiede
 * l'accesso alle figure per il check dei riferimenti (A04), e senza il registro
 * figure la rimozione protetta non è verificabile. */
static void test_delete_rifiuta_figure_null(void)
{
    geo_points svc;

    geo_points_init(&svc);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_points_delete(&svc, NULL,
                                            (geo_point_id){ .value = 1 }));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_delete_rimuove_punto_non_referenziato);
    RUN_TEST(test_delete_punto_referenziato_rifiutato);
    RUN_TEST(test_delete_rifiuta_id_inesistente);
    RUN_TEST(test_delete_rifiuta_servizio_null);
    RUN_TEST(test_delete_rifiuta_figure_null);
    return UNITY_END();
}
