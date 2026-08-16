/*
 * Suite unit per la creazione della figura come risorsa del servizio (nodo
 * C09, coppia RED di C10).
 *
 * Contratto (UC-07 da A02; A03, A09): geo_figures_create valida i metadati al
 * confine (label non NULL, non vuota, lunghezza al più GEO_FIGURE_LABEL_MAX),
 * assegna alla figura un id opaco stabile non zero, la registra nel servizio
 * come risorsa dell'utente owner e restituisce il record completo (id, label,
 * owner). Rifiuta metadati non validi e payload NULL (servizio, label o out)
 * con un geo_status non GEO_OK.
 *
 * "Persistito" al livello servizio: geo_figures_get sull'id restituito deve
 * ritrovare lo stesso record (id, label, owner) e rifiutare un id mai creato.
 * La persistenza reale è di competenza del ramo D (D06/D07); qui il servizio
 * tiene un registro in memoria minimo (GEO_FIGURES_MAX), il punto di aggancio
 * per la porta repository.
 *
 * Stato RED atteso con lo stub di C09: falliscono per asserzione i test che
 * esigono id assegnato (test_create_assegna_id_e_owner, test_create_id_unici)
 * e figura persistita (test_create_persiste_figura), mentre i test di rifiuto
 * e di limite passano già (la validazione dei confini è nello stub). C10
 * implementa assegnazione id e registro.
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

/* Metadati validi: la creazione assegna un id non zero, copia la label e
 * registra l'owner richiesto. Con lo stub fallisce su id non assegnato. */
static void test_create_assegna_id_e_owner(void)
{
    geo_figures svc;
    geo_figure_record rec;
    geo_status st;

    geo_figures_init(&svc);
    rec.id.value = 0;

    st = geo_figures_create(&svc, (geo_owner_id){ .value = 42 },
                            "cubo", &rec);

    TEST_ASSERT_EQUAL(GEO_OK, st);
    TEST_ASSERT_NOT_EQUAL_UINT64(0, rec.id.value);
    TEST_ASSERT_EQUAL_STRING("cubo", rec.label);
    TEST_ASSERT_EQUAL_UINT64(42, rec.owner.value);
}

/* Due creazioni assegnano id diversi: l'id opaco è stabile e non riusato.
 * Con lo stub fallisce perché entrambi gli id restano 0. */
static void test_create_id_unici(void)
{
    geo_figures svc;
    geo_figure_record a;
    geo_figure_record b;

    geo_figures_init(&svc);

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 1 },
                                         "cubo", &a));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 2 },
                                         "tetraedro", &b));
    TEST_ASSERT_NOT_EQUAL_UINT64(a.id.value, b.id.value);
}

/* La figura creata è persistita: geo_figures_get sull'id ritrova lo stesso
 * record (id, label, owner). Con lo stub fallisce perché la lettura non è
 * implementata. */
static void test_create_persiste_figura(void)
{
    geo_figures svc;
    geo_figure_record created;
    geo_figure_record loaded;
    geo_status st;

    geo_figures_init(&svc);

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 7 },
                                         "triangolo", &created));
    st = geo_figures_get(&svc, created.id, &loaded);
    TEST_ASSERT_EQUAL(GEO_OK, st);
    TEST_ASSERT_EQUAL_UINT64(created.id.value, loaded.id.value);
    TEST_ASSERT_EQUAL_STRING("triangolo", loaded.label);
    TEST_ASSERT_EQUAL_UINT64(7, loaded.owner.value);
}

/* Un id mai creato non è nel registro: geo_figures_get fallisce. */
static void test_get_rifiuta_id_mai_creato(void)
{
    geo_figures svc;
    geo_figure_record rec;

    geo_figures_init(&svc);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_get(&svc,
                                          (geo_figure_id){ .value = 999 },
                                          &rec));
}

/* Ownership (A09): la figura creata appartiene all'utente che la richiede;
 * due utenti diversi ottengono ognuno la propria risorsa. */
static void test_create_ownership_utente_richiedente(void)
{
    geo_figures svc;
    geo_figure_record per_alice;
    geo_figure_record per_bob;

    geo_figures_init(&svc);

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 10 },
                                         "cubo", &per_alice));
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 20 },
                                         "cubo", &per_bob));

    TEST_ASSERT_EQUAL_UINT64(10, per_alice.owner.value);
    TEST_ASSERT_EQUAL_UINT64(20, per_bob.owner.value);
}

/* Metadati non validi: label NULL viene rifiutata (payload mancante, UC-07). */
static void test_create_rifiuta_label_null(void)
{
    geo_figures svc;
    geo_figure_record rec;

    geo_figures_init(&svc);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_create(&svc, (geo_owner_id){ .value = 1 },
                                             NULL, &rec));
}

/* Metadati non validi: label vuota viene rifiutata. */
static void test_create_rifiuta_label_vuota(void)
{
    geo_figures svc;
    geo_figure_record rec;

    geo_figures_init(&svc);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_create(&svc, (geo_owner_id){ .value = 1 },
                                             "", &rec));
}

/* Metadati non validi: label oltre la lunghezza massima viene rifiutata. */
static void test_create_rifiuta_label_troppo_lunga(void)
{
    geo_figures svc;
    geo_figure_record rec;
    char label[GEO_FIGURE_LABEL_MAX + 2];
    size_t i;

    geo_figures_init(&svc);

    for (i = 0; i < sizeof(label) - 1; ++i) {
        label[i] = 'a';
    }
    label[sizeof(label) - 1] = '\0';

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_create(&svc, (geo_owner_id){ .value = 1 },
                                             label, &rec));
}

/* La lunghezza massima esatta è accettata (valore limite della fascia). */
static void test_create_accetta_label_lunghezza_massima(void)
{
    geo_figures svc;
    geo_figure_record rec;
    char label[GEO_FIGURE_LABEL_MAX + 1];
    size_t i;

    geo_figures_init(&svc);

    for (i = 0; i < GEO_FIGURE_LABEL_MAX; ++i) {
        label[i] = 'b';
    }
    label[GEO_FIGURE_LABEL_MAX] = '\0';

    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_figures_create(&svc, (geo_owner_id){ .value = 1 },
                                         label, &rec));
    TEST_ASSERT_EQUAL_STRING(label, rec.label);
}

/* Payload NULL: out NULL viene rifiutato. */
static void test_create_rifiuta_out_null(void)
{
    geo_figures svc;

    geo_figures_init(&svc);

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_create(&svc, (geo_owner_id){ .value = 1 },
                                             "cubo", NULL));
}

/* Payload NULL: servizio NULL viene rifiutato. */
static void test_create_rifiuta_servizio_null(void)
{
    geo_figure_record rec;

    TEST_ASSERT_NOT_EQUAL(GEO_OK,
                          geo_figures_create(NULL, (geo_owner_id){ .value = 1 },
                                             "cubo", &rec));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_create_assegna_id_e_owner);
    RUN_TEST(test_create_id_unici);
    RUN_TEST(test_create_persiste_figura);
    RUN_TEST(test_get_rifiuta_id_mai_creato);
    RUN_TEST(test_create_ownership_utente_richiedente);
    RUN_TEST(test_create_rifiuta_label_null);
    RUN_TEST(test_create_rifiuta_label_vuota);
    RUN_TEST(test_create_rifiuta_label_troppo_lunga);
    RUN_TEST(test_create_accetta_label_lunghezza_massima);
    RUN_TEST(test_create_rifiuta_out_null);
    RUN_TEST(test_create_rifiuta_servizio_null);
    return UNITY_END();
}
