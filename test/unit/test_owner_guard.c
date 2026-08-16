/*
 * Suite unit per la guardia di ownership (nodo F11, coppia RED di F12).
 *
 * Contratto (A09, A15; geo_owner_guard.h): ogni RPC che targetizza una risorsa
 * per id (sposta punto, rimuovi punto, aggiungi faccia, colore, area, volume)
 * deve verificare che la risorsa appartenga all'utente autenticato PRIMA di
 * invocare l'handler. È il secondo livello del modello di accesso a due livelli
 * (X4 di A15), dopo l'autenticazione dell'interceptor F10. I casi:
 *  - la risorsa altrui è rifiutata (UC-17, M4.1): NOT_FOUND, e l'handler NON
 *    viene invocato (nessun side effect, invariante X3);
 *  - anti-enumerazione (M2.1): la risorsa altrui risponde IDENTICA, status, a
 *    un id inesistente, con un test esplicito di confronto;
 *  - ordine anti-enumerazione (M4.3): la guardia risolve e controlla
 *    l'ownership PRIMA della validazione di dominio: un id altrui con input
 *    invalido risponde come un id inesistente (NOT_FOUND), non come un input
 *    invalido;
 *  - positivo (UC-17): A opera sulle proprie risorse e la guardia autorizza
 *    (GEO_OK); le operazioni la cui implementazione di dominio esiste (C08,
 *    C12, C20) vengono eseguite e producono la modifica;
 *  - invariante figura-punto (M4.2): B non può referenziare i punti di A in
 *    una propria figura, aggiunta faccia rifiutata dal dominio (C12);
 *  - indipendenza (O4.1): le risorse di B restano intatte dopo le operazioni
 *    di A;
 *  - nessun effetto collaterale: ogni tentativo di B sulle risorse di A è
 *    rifiutato e le risorse di A restano invariate;
 *  - input NULL (points/figures): GEO_ERR_INVALID_ARG (STANDARD-C.md §4).
 *
 * La guardia testata è geo_owner_guard_point/geo_owner_guard_figure
 * (src/geo/geo_owner_guard.h): le funzioni C che l'adapter gRPC (B07/E14)
 * chiamerà PRIMA di ogni handler per-id, con l'id dal contesto iniettato da
 * F10. La suite esercita la guardia come l'adapter la consumerà
 * (guarded_*_call: guardia PRIMA dell'handler, operazione solo su GEO_OK),
 * così il test definisce il contratto di aggancio di F12 e verifica il
 * fail-secure (nessuna esecuzione su rifiuto).
 *
 * Stato RED atteso con lo stub di F11 (src/geo/geo_owner_guard.c: rifiuta
 * sempre con GEO_ERR_NOT_FOUND, tranne i NULL): falliscono per asserzione i
 * test di accettazione (test_owner_guarda_punto_proprio_autorizza,
 * test_owner_guarda_figura_propria_autorizza e
 * test_risorse_B_indipendenti_da_operazioni_A: Expected GEO_OK, la guardia non
 * autorizza mai). Passano già i test di rifiuto, di uniformità
 * anti-enumerazione, di ordine, dell'invariante, di indipendenza sotto rifiuto
 * e di input NULL (lo stub collassa tutto su NOT_FOUND e rispetta i NULL).
 * F12 implementa la risoluzione e il confronto owner per portare la suite a
 * verde.
 *
 * Runner: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2). Isolamento: setUp inizializza registri punti e figure
 * freschi per ogni test, nessuno stato condiviso.
 */

#include "unity.h"
#include "geo_owner_guard.h" /* geo_owner_guard_point/figure (F11/F12) */
#include "geo_points.h"      /* geo_points, geo_point_record (C04) */
#include "geo_figures.h"     /* geo_figures, geo_figure_record (C10) */

#include <math.h>    /* NAN: input invalido nel test dell'ordine (M4.3) */
#include <stddef.h>  /* size_t */

void setUp(void);
void tearDown(void);

/* I due attori dello scenario UC-17 (A09): A possiede le risorse, B è
 * l'utente estraneo che tenta di accedervi. */
#define OWNER_A_VALUE 1001u
#define OWNER_B_VALUE 2002u
#define OWNER_A ((geo_owner_id){ .value = OWNER_A_VALUE })
#define OWNER_B ((geo_owner_id){ .value = OWNER_B_VALUE })

static geo_points pts;   /* registro punti del servizio */
static geo_figures figs; /* registro figure del servizio */

void setUp(void)
{
    geo_points_init(&pts);
    geo_figures_init(&figs);
}

void tearDown(void)
{
}

/* ---------------------------------------------------------------- helper */

/* Crea un punto per l'owner dato e ne copia l'id in out_id (pattern C05). */
static void crea_punto(geo_owner_id owner, double x, double y, double z,
                       geo_point_id *out_id)
{
    geo_point_record rec;

    TEST_ASSERT_EQUAL(GEO_OK, geo_points_create(&pts, owner, x, y, z, &rec));
    *out_id = rec.id;
}

/* Crea tre punti non collineari dell'owner dato in v[3] (pattern C11): la base
 * per una faccia valida. */
static void crea_triangolo(geo_owner_id owner, geo_point_id v[3])
{
    crea_punto(owner, 0.0, 0.0, 0.0, &v[0]);
    crea_punto(owner, 1.0, 0.0, 0.0, &v[1]);
    crea_punto(owner, 0.0, 1.0, 0.0, &v[2]);
}

/*
 * Contratto di aggancio F12 (adapter gRPC B07/E14): la guardia è chiamata
 * PRIMA dell'handler; solo su GEO_OK l'operazione protetta viene eseguita.
 * Ritorna la status che l'adapter risponderebbe (della guardia su rifiuto,
 * dell'operazione su autorizzazione) e scrive in *ran se l'operazione è stata
 * eseguita (1) o rifiutata prima dell'esecuzione (0, invariante X3).
 */

static geo_status guarded_point_move(geo_point_id id, geo_owner_id owner,
                                     double x, double y, double z, int *ran)
{
    geo_status st = geo_owner_guard_point(&pts, id, owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st; /* rifiutata: l'handler NON viene invocato (X3) */
    }
    *ran = 1;
    return geo_points_move(&pts, owner, id, x, y, z);
}

static geo_status guarded_point_delete(geo_point_id id, geo_owner_id owner,
                                       int *ran)
{
    geo_status st = geo_owner_guard_point(&pts, id, owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    *ran = 1;
    return geo_points_delete(&pts, &figs, id);
}

static geo_status guarded_figure_add_face(geo_figure_id fig, geo_owner_id owner,
                                          const geo_point_id *v, size_t n,
                                          int *ran)
{
    geo_face face_out;
    geo_status st = geo_owner_guard_figure(&figs, fig, owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    *ran = 1;
    return geo_figures_add_face(&figs, &pts, fig, v, n, &face_out);
}

static geo_status guarded_figure_set_color(geo_figure_id fig, geo_owner_id owner,
                                           geo_color color, int *ran)
{
    geo_status st = geo_owner_guard_figure(&figs, fig, owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    *ran = 1;
    return geo_figures_set_color(&figs, fig, color);
}

static geo_status guarded_figure_area(geo_figure_id fig, geo_owner_id owner,
                                      int *ran)
{
    double out;
    geo_status st = geo_owner_guard_figure(&figs, fig, owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    *ran = 1;
    return geo_figures_measure_area(&figs, &pts, fig, &out);
}

static geo_status guarded_figure_volume(geo_figure_id fig, geo_owner_id owner,
                                        int *ran)
{
    double out;
    geo_status st = geo_owner_guard_figure(&figs, fig, owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    *ran = 1;
    return geo_figures_measure_volume(&figs, &pts, fig, &out);
}

/* ------------------------------------------------- punto altrui (M4.1) */

/* Il punto di A tentato da B: la guardia rifiuta (NOT_FOUND) e l'operazione
 * NON viene eseguita (spostamento e rimozione), senza effetti sul punto di A
 * (X3). Passa con lo stub (rifiuta tutto). */
static void test_guard_punto_altrui_rifiutato_senza_esecuzione(void)
{
    geo_point_id pA;
    geo_point_record loaded;
    int ran;

    crea_punto(OWNER_A, 1.0, 2.0, 3.0, &pA);

    /* Guardia: risorsa di A, chiamante B -> NOT_FOUND (UC-17/M4.1). */
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, geo_owner_guard_point(&pts, pA, OWNER_B));
    /* Spostamento di B su pA: rifiutato, l'handler non viene invocato. */
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      guarded_point_move(pA, OWNER_B, 9.0, 9.0, 9.0, &ran));
    TEST_ASSERT_EQUAL(0, ran);
    /* Rimozione di B su pA: rifiutata, il punto resta nel registro. */
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, guarded_point_delete(pA, OWNER_B, &ran));
    TEST_ASSERT_EQUAL(0, ran);

    /* Nessun side effect (X3): id, owner e coordinate intatti. */
    TEST_ASSERT_EQUAL(GEO_OK, geo_points_get(&pts, pA, &loaded));
    TEST_ASSERT_EQUAL_UINT64(OWNER_A_VALUE, loaded.owner.value);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, loaded.coords.x);
    TEST_ASSERT_EQUAL_DOUBLE(2.0, loaded.coords.y);
    TEST_ASSERT_EQUAL_DOUBLE(3.0, loaded.coords.z);
}

/* ------------------------------------------------- figura altrui (M4.1) */

/* La figura di A tentata da B: la guardia rifiuta (NOT_FOUND) e nessuna
 * operazione (faccia, colore, area, volume) viene eseguita, senza effetti sulla
 * figura di A (X3). Passa con lo stub (rifiuta tutto). */
static void test_guard_figura_altrui_rifiutata_senza_esecuzione(void)
{
    geo_point_id vA[3];
    geo_figure_record fA;
    geo_figure_record loaded;
    geo_color color = { 10, 20, 30 };
    int ran;

    crea_triangolo(OWNER_A, vA);
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_create(&figs, OWNER_A, "fig-A", &fA));

    /* Guardia: figura di A, chiamante B -> NOT_FOUND. */
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      geo_owner_guard_figure(&figs, fA.id, OWNER_B));
    /* Aggiunta faccia di B su fA: rifiutata, l'handler non viene invocato. */
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      guarded_figure_add_face(fA.id, OWNER_B, vA, 3, &ran));
    TEST_ASSERT_EQUAL(0, ran);
    /* Colore di B su fA: rifiutato. */
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      guarded_figure_set_color(fA.id, OWNER_B, color, &ran));
    TEST_ASSERT_EQUAL(0, ran);
    /* Area e volume di B su fA: rifiutati, il calcolo non viene eseguito. */
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, guarded_figure_area(fA.id, OWNER_B, &ran));
    TEST_ASSERT_EQUAL(0, ran);
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, guarded_figure_volume(fA.id, OWNER_B, &ran));
    TEST_ASSERT_EQUAL(0, ran);

    /* Nessun side effect (X3): figura ancora vuota e senza colore. */
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&figs, fA.id, &loaded));
    TEST_ASSERT_EQUAL_UINT64(0, loaded.face_count);
    TEST_ASSERT_EQUAL(0, loaded.has_color ? 1 : 0);
}

/* --------------------------------- anti-enumerazione punto (M2.1) */

/* M2.1: la risposta per una risorsa altrui è IDENTICA, status, alla risposta
 * per un id inesistente, con il confronto esplicito richiesto da A09. Passa con
 * lo stub (collassa tutto su NOT_FOUND). */
static void test_anti_enumerazione_punto_altrui_uguale_inesistente(void)
{
    geo_point_id pA;
    geo_status st_foreign;
    geo_status st_missing;

    crea_punto(OWNER_A, 0.0, 0.0, 0.0, &pA);

    st_foreign = geo_owner_guard_point(&pts, pA, OWNER_B);                 /* altrui */
    st_missing = geo_owner_guard_point(&pts, (geo_point_id){ .value = 424242 },
                                       OWNER_B);                           /* inesistente */

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, st_foreign);
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, st_missing);
    TEST_ASSERT_EQUAL(st_foreign, st_missing); /* confronto esplicito (A09) */
}

/* -------------------------------- anti-enumerazione figura (M2.1) */

/* Come sopra per la figura, inclusa la normalizzazione dell'INVALID_ARG di
 * geo_figures_get su NOT_FOUND. Passa con lo stub. */
static void test_anti_enumerazione_figura_altrui_uguale_inesistente(void)
{
    geo_figure_record fA;
    geo_status st_foreign;
    geo_status st_missing;

    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_create(&figs, OWNER_A, "fig-A", &fA));

    st_foreign = geo_owner_guard_figure(&figs, fA.id, OWNER_B);             /* altrui */
    st_missing = geo_owner_guard_figure(&figs, (geo_figure_id){ .value = 777 },
                                        OWNER_B);                           /* inesistente */

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, st_foreign);
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, st_missing);
    TEST_ASSERT_EQUAL(st_foreign, st_missing); /* confronto esplicito (A09) */
}

/* ------------------------ ordine anti-enumerazione (M4.3) */

/* M4.3: la guardia risolve e controlla l'ownership PRIMA della validazione di
 * dominio. Un punto altrui con coordinate non valide (NAN) risponde come
 * risorsa altrui (NOT_FOUND dalla guardia), non come input invalido: la
 * validazione non viene mai raggiunta. Passa con lo stub (rifiuta tutto). */
static void test_ordine_guardia_prima_validazione_dominio(void)
{
    geo_point_id pA;
    int ran;

    crea_punto(OWNER_A, 1.0, 2.0, 3.0, &pA);

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
                      guarded_point_move(pA, OWNER_B, NAN, 0.0, 0.0, &ran));
    TEST_ASSERT_EQUAL(0, ran);
}

/* ------------------------------ punto proprio autorizzato (positivo) */

/* UC-17 positivo: A è autorizzato sul proprio punto (GEO_OK) e la rimozione di
 * un proprio punto non referenziato viene eseguita (C08). Con lo stub fallisce
 * (Expected GEO_OK: la guardia non autorizza mai): F12 implementa la
 * risoluzione e il confronto owner. */
static void test_owner_guarda_punto_proprio_autorizza(void)
{
    geo_point_id pA;
    geo_point_id pDaCancellare;
    geo_point_record loaded;
    int ran;

    crea_punto(OWNER_A, 1.0, 2.0, 3.0, &pA);
    crea_punto(OWNER_A, 5.0, 5.0, 5.0, &pDaCancellare);

    /* Guardia: punto di A, chiamante A -> GEO_OK. */
    TEST_ASSERT_EQUAL(GEO_OK, geo_owner_guard_point(&pts, pA, OWNER_A));
    /* Rimozione di un proprio punto non referenziato: autorizzata ed eseguita. */
    TEST_ASSERT_EQUAL(GEO_OK, guarded_point_delete(pDaCancellare, OWNER_A, &ran));
    TEST_ASSERT_EQUAL(1, ran);
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, geo_points_get(&pts, pDaCancellare, &loaded));
}

/* ----------------------------- figura propria autorizzata (positivo) */

/* UC-17 positivo: A è autorizzato sulla propria figura (GEO_OK); aggiunta
 * faccia (C12) e colore (C20) vengono eseguiti e persistiti. Con lo stub
 * fallisce (Expected GEO_OK): F12 implementa la risoluzione e il confronto
 * owner. */
static void test_owner_guarda_figura_propria_autorizza(void)
{
    geo_point_id vA[3];
    geo_figure_record fA;
    geo_figure_record loaded;
    geo_color color = { 1, 2, 3 };
    int ran;

    crea_triangolo(OWNER_A, vA);
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_create(&figs, OWNER_A, "fig-A", &fA));

    /* Guardia: figura di A, chiamante A -> GEO_OK. */
    TEST_ASSERT_EQUAL(GEO_OK, geo_owner_guard_figure(&figs, fA.id, OWNER_A));
    /* Aggiunta faccia con i propri punti: autorizzata ed eseguita (C12). */
    TEST_ASSERT_EQUAL(GEO_OK, guarded_figure_add_face(fA.id, OWNER_A, vA, 3, &ran));
    TEST_ASSERT_EQUAL(1, ran);
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&figs, fA.id, &loaded));
    TEST_ASSERT_EQUAL_UINT64(1, loaded.face_count);
    /* Colore: autorizzato ed eseguito (C20). */
    TEST_ASSERT_EQUAL(GEO_OK, guarded_figure_set_color(fA.id, OWNER_A, color, &ran));
    TEST_ASSERT_EQUAL(1, ran);
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&figs, fA.id, &loaded));
    TEST_ASSERT_EQUAL(1, loaded.has_color ? 1 : 0);
}

/* ------------------------- invariante figura-punto (M4.2) */

/* M4.2: l'invariante figura-punto vive nel dominio (C12): B non può
 * referenziare i punti di A in una propria figura, l'aggiunta faccia è
 * rifiutata senza effetti sulla figura di B. Passa con lo stub (non coinvolge
 * la guardia: è il controllo di dominio). */
static void test_invariante_figura_punto_B_non_referenzia_punti_A(void)
{
    geo_point_id vA[3];
    geo_figure_record fB;
    geo_figure_record loaded;
    geo_face face;

    crea_triangolo(OWNER_A, vA); /* punti di A */
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_create(&figs, OWNER_B, "fig-B", &fB));

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_add_face(&figs, &pts, fB.id, vA, 3, &face));
    /* Nessun effetto collaterale: la figura di B resta vuota. */
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&figs, fB.id, &loaded));
    TEST_ASSERT_EQUAL_UINT64(0, loaded.face_count);
}

/* --------------------------- indipendenza delle risorse (O4.1) */

/* O4.1: le operazioni di A sulle proprie risorse non toccano le risorse di B,
 * che restano intatte. Con lo stub fallisce sul primo GEO_OK (A non è
 * autorizzato): F12 implementa la risoluzione e il confronto owner. */
static void test_risorse_B_indipendenti_da_operazioni_A(void)
{
    geo_point_id vA[3];
    geo_point_id vB[3];
    geo_figure_record fA;
    geo_figure_record fB;
    geo_figure_record loaded;
    geo_face face;
    geo_color color = { 5, 6, 7 };
    int ran;

    crea_triangolo(OWNER_A, vA);
    crea_triangolo(OWNER_B, vB);
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_create(&figs, OWNER_A, "fig-A", &fA));
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_create(&figs, OWNER_B, "fig-B", &fB));
    /* B costruisce una propria figura con la propria faccia. */
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_add_face(&figs, &pts, fB.id, vB, 3, &face));

    /* A opera sulle proprie risorse: faccia e colore. */
    TEST_ASSERT_EQUAL(GEO_OK, guarded_figure_add_face(fA.id, OWNER_A, vA, 3, &ran));
    TEST_ASSERT_EQUAL(1, ran);
    TEST_ASSERT_EQUAL(GEO_OK, guarded_figure_set_color(fA.id, OWNER_A, color, &ran));
    TEST_ASSERT_EQUAL(1, ran);

    /* Le risorse di B restano indipendenti (O4.1): 1 faccia, nessun colore. */
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&figs, fB.id, &loaded));
    TEST_ASSERT_EQUAL_UINT64(1, loaded.face_count);
    TEST_ASSERT_EQUAL_UINT64(vB[0].value, loaded.faces[0].vertex_ids[0].value);
    TEST_ASSERT_EQUAL(0, loaded.has_color ? 1 : 0);
}

/* ---------------------- nessun effetto collaterale su A (X3) */

/* X3: dopo ogni tentativo di B sulle risorse di A (sposta, rimuovi, faccia,
 * colore, area, volume), le risorse di A restano invariate. Passa con lo stub
 * (tutto rifiutato, nulla eseguito). */
static void test_nessun_effetto_collaterale_sulle_risorse_A(void)
{
    geo_point_id pA;
    geo_point_id vA[3];
    geo_figure_record fA;
    geo_point_record loaded_p;
    geo_figure_record loaded_f;
    geo_color color = { 1, 1, 1 };
    int ran;

    crea_punto(OWNER_A, 1.0, 2.0, 3.0, &pA);
    crea_triangolo(OWNER_A, vA);
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_create(&figs, OWNER_A, "fig-A", &fA));

    /* B tenta ogni operazione sulle risorse di A: tutte rifiutate. */
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, guarded_point_move(pA, OWNER_B, 0.0, 0.0, 0.0, &ran));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, guarded_point_delete(pA, OWNER_B, &ran));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, guarded_figure_add_face(fA.id, OWNER_B, vA, 3, &ran));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, guarded_figure_set_color(fA.id, OWNER_B, color, &ran));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, guarded_figure_area(fA.id, OWNER_B, &ran));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND, guarded_figure_volume(fA.id, OWNER_B, &ran));

    /* Nessun side effect: il punto di A è intatto (id, owner, coordinate). */
    TEST_ASSERT_EQUAL(GEO_OK, geo_points_get(&pts, pA, &loaded_p));
    TEST_ASSERT_EQUAL_UINT64(pA.value, loaded_p.id.value);
    TEST_ASSERT_EQUAL_UINT64(OWNER_A_VALUE, loaded_p.owner.value);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, loaded_p.coords.x);
    TEST_ASSERT_EQUAL_DOUBLE(2.0, loaded_p.coords.y);
    TEST_ASSERT_EQUAL_DOUBLE(3.0, loaded_p.coords.z);
    /* La figura di A è intatta (vuota, senza colore). */
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&figs, fA.id, &loaded_f));
    TEST_ASSERT_EQUAL_UINT64(0, loaded_f.face_count);
    TEST_ASSERT_EQUAL(0, loaded_f.has_color ? 1 : 0);
}

/* ------------------------------------------------- input NULL (M1.8) */

/* points/figures NULL: errore di programmazione, GEO_ERR_INVALID_ARG
 * (STANDARD-C.md §4). Passa con lo stub (che rispetta i NULL). */
static void test_rifiuta_input_null(void)
{
    geo_owner_id owner = { .value = OWNER_A_VALUE };

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_owner_guard_point(NULL, (geo_point_id){ .value = 1 },
                                            owner));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
                      geo_owner_guard_figure(NULL, (geo_figure_id){ .value = 1 },
                                             owner));
}

/* ------------------------------------------------------------ runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_guard_punto_altrui_rifiutato_senza_esecuzione);
    RUN_TEST(test_guard_figura_altrui_rifiutata_senza_esecuzione);
    RUN_TEST(test_anti_enumerazione_punto_altrui_uguale_inesistente);
    RUN_TEST(test_anti_enumerazione_figura_altrui_uguale_inesistente);
    RUN_TEST(test_ordine_guardia_prima_validazione_dominio);
    RUN_TEST(test_owner_guarda_punto_proprio_autorizza);
    RUN_TEST(test_owner_guarda_figura_propria_autorizza);
    RUN_TEST(test_invariante_figura_punto_B_non_referenzia_punti_A);
    RUN_TEST(test_risorse_B_indipendenti_da_operazioni_A);
    RUN_TEST(test_nessun_effetto_collaterale_sulle_risorse_A);
    RUN_TEST(test_rifiuta_input_null);
    return UNITY_END();
}
