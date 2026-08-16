/*
 * Suite contract per il mapping errore di dominio -> status gRPC (nodo E11,
 * coppia RED di E12).
 *
 * Contratto (A07 tabella di mapping; A09 collasso anti-enumerazione; A02 UC-19
 * errori mappati con messaggio sicuro):
 *  - ogni geo_status del catalogo mappa allo status gRPC atteso (tabella A07),
 *    espresso nel mirror geo_grpc_status (geo_contract_status.h) con i valori
 *    numerici del canone google/rpc/code.proto: testabile senza protoc e
 *    castabile al tipo gRPC reale da E12/E14 (A14);
 *  - GEO_ERR_FOREIGN_OWNER produce lo STESSO status e lo STESSO messaggio di
 *    GEO_ERR_NOT_FOUND, byte per byte (collasso anti-enumerazione A09): il
 *    client non può distinguere una risorsa altrui da una inesistente;
 *  - i messaggi esposti sono sicuri: stringhe fisse, generiche e documentate,
 *    una per status, senza dettagli interni (A07). Lo verifica un allowlist di
 *    messaggi noti, così un futuro geo_status con un messaggio interpolato o
 *    internamente dettagliato viene catturato alla fonte;
 *  - out_msg NULL o out_msg_cap 0 -> GEO_GRPC_INVALID_ARGUMENT (errore di
 *    programmazione, STANDARD-C.md §4).
 *
 * Stato RED atteso con lo stub di E11 (geo_contract_status_to_grpc che
 * restituisce sempre GEO_GRPC_INVALID_ARGUMENT con messaggio "stub"):
 * falliscono per asserzione i test della tabella (status atteso diverso da
 * INVALID_ARGUMENT, messaggio atteso diverso da "stub"), il collasso e
 * l'allowlist ("stub" non è un messaggio noto); passano già i test del payload
 * NULL (lo stub rispetta i NULL) e dell'allineamento del mirror al canone
 * (verificano solo le costanti dell'enum, non la funzione). E12 implementa la
 * tabella per portare a verde i tre test che mappano.
 *
 * Runner della suite: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2).
 */

#include "unity.h"
#include "geo_contract_status.h"

#include <stddef.h> /* size_t */
#include <string.h> /* strlen, strcmp, memcmp */

void setUp(void);
void tearDown(void);

void setUp(void)
{
}

void tearDown(void)
{
}

/* Messaggi fissi del catalogo (A07): l'allowlist è il contratto di sicurezza
 * "stringhe fisse, senza dettagli interni". L'ordine non conta, conta l'arità. */
static const char *const g_messaggi_sicuri[] = {
    "",
    "argomento non valido",
    "risorsa non trovata",
    "risorse esaurite",
    "figura degenere",
    "topologia non valida",
    "volume non calcolabile",
    "valore fuori dal range rappresentabile",
    "conflitto di modifica",
};

static int messaggio_sicuro(const char *msg)
{
    size_t i;

    for (i = 0; i < sizeof(g_messaggi_sicuri) / sizeof(g_messaggi_sicuri[0]); ++i) {
        if (strcmp(msg, g_messaggi_sicuri[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

/* La tabella completa di A07: ogni geo_status mappa allo status gRPC atteso e
 * al messaggio sicuro atteso. Con lo stub fallisce già alla prima riga
 * (GEO_OK -> Expected 0 Was 3: lo stub restituisce sempre INVALID_ARGUMENT). */
static void test_mappa_tabella_a07(void)
{
    static const struct {
        geo_status st;
        geo_grpc_status gs;
        const char *msg;
    } tabella[] = {
        { GEO_OK,                       GEO_GRPC_OK,                  "" },
        { GEO_ERR_INVALID_ARG,          GEO_GRPC_INVALID_ARGUMENT,    "argomento non valido" },
        { GEO_ERR_NOT_FOUND,            GEO_GRPC_NOT_FOUND,           "risorsa non trovata" },
        { GEO_ERR_FOREIGN_OWNER,        GEO_GRPC_NOT_FOUND,           "risorsa non trovata" },
        { GEO_ERR_CAPACITY,             GEO_GRPC_RESOURCE_EXHAUSTED,  "risorse esaurite" },
        { GEO_ERR_DEGENERATE,           GEO_GRPC_INVALID_ARGUMENT,    "figura degenere" },
        { GEO_ERR_TOPOLOGY,             GEO_GRPC_FAILED_PRECONDITION, "topologia non valida" },
        { GEO_ERR_VOLUME_NOT_COMPUTABLE, GEO_GRPC_FAILED_PRECONDITION, "volume non calcolabile" },
        { GEO_ERR_OVERFLOW,             GEO_GRPC_OUT_OF_RANGE,        "valore fuori dal range rappresentabile" },
        { GEO_ERR_CONFLICT,             GEO_GRPC_ABORTED,             "conflitto di modifica" },
    };
    size_t i;

    for (i = 0; i < sizeof(tabella) / sizeof(tabella[0]); ++i) {
        char msg[64] = { 0 };
        geo_grpc_status gs = geo_contract_status_to_grpc(tabella[i].st, msg, sizeof msg);

        TEST_ASSERT_EQUAL(tabella[i].gs, gs);
        TEST_ASSERT_EQUAL_STRING(tabella[i].msg, msg);
    }
}

/* Collasso anti-enumerazione (A09): una risorsa altrui risponde come una
 * risorsa inesistente, status NOT_FOUND e messaggio NOT_FOUND, non il codice di
 * ownership interno. Il client non deve poter distinguere FOREIGN_OWNER da
 * NOT_FOUND, per non confermare l'esistenza della risorsa. Con lo stub fallisce
 * sul primo assert (Expected 5 Was 3: lo stub restituisce INVALID_ARGUMENT, non
 * NOT_FOUND). */
static void test_collasso_foreign_owner_su_not_found(void)
{
    char msg_foreign[64] = { 0 };
    char msg_not_found[64] = { 0 };
    geo_grpc_status gs_foreign;
    geo_grpc_status gs_not_found;

    gs_foreign = geo_contract_status_to_grpc(GEO_ERR_FOREIGN_OWNER, msg_foreign, sizeof msg_foreign);
    gs_not_found = geo_contract_status_to_grpc(GEO_ERR_NOT_FOUND, msg_not_found, sizeof msg_not_found);

    /* La risorsa altrui NON espone il proprio codice: risponde come NOT_FOUND. */
    TEST_ASSERT_EQUAL(GEO_GRPC_NOT_FOUND, gs_foreign);
    TEST_ASSERT_EQUAL_STRING("risorsa non trovata", msg_foreign);
    /* E l'identità con NOT_FOUND è totale, byte per byte: stessa lunghezza e
     * stessi byte fino al NUL incluso, non solo uguaglianza di stringa letta
     * fino al terminatore. */
    TEST_ASSERT_EQUAL(GEO_GRPC_NOT_FOUND, gs_not_found);
    TEST_ASSERT_EQUAL(gs_not_found, gs_foreign);
    TEST_ASSERT_EQUAL_INT((int)strlen(msg_not_found), (int)strlen(msg_foreign));
    TEST_ASSERT_EQUAL_INT(0, memcmp(msg_not_found, msg_foreign, strlen(msg_not_found) + 1));
}

/* Messaggi sicuri (A07): per ogni geo_status del catalogo il messaggio esposto
 * è una stringa fissa nota, senza dettagli interni. L'allowlist è il contratto:
 * un geo_status futuro (aggiunto al catalogo senza aggiornare questa suite)
 * con un messaggio interpolato o internamente dettagliato fallisce qui, alla
 * fonte. Con lo stub fallisce: "stub" non è nell'allowlist. */
static void test_messaggi_sicuri_allowlist(void)
{
    int i;

    for (i = (int)GEO_OK; i <= (int)GEO_ERR_CONFLICT; ++i) {
        char msg[64] = { 0 };
        geo_grpc_status gs = geo_contract_status_to_grpc((geo_status)i, msg, sizeof msg);

        TEST_ASSERT_TRUE_MESSAGE(messaggio_sicuro(msg),
            "messaggio esposto non in allowlist: contiene dettagli interni?");
        (void)gs;
    }
}

/* Input NULL / cap 0 (STANDARD-C.md §4): errore di programmazione, mappato su
 * GEO_GRPC_INVALID_ARGUMENT. Guard: passa già con lo stub (che rispetta i
 * NULL). */
static void test_rifiuta_input_null(void)
{
    char msg[64] = { 0 };

    TEST_ASSERT_EQUAL(GEO_GRPC_INVALID_ARGUMENT,
        geo_contract_status_to_grpc(GEO_ERR_NOT_FOUND, NULL, sizeof msg));
    TEST_ASSERT_EQUAL(GEO_GRPC_INVALID_ARGUMENT,
        geo_contract_status_to_grpc(GEO_ERR_NOT_FOUND, msg, 0));
    TEST_ASSERT_EQUAL(GEO_GRPC_INVALID_ARGUMENT,
        geo_contract_status_to_grpc(GEO_ERR_NOT_FOUND, NULL, 0));
}

/* Allineamento del mirror al canone google/rpc/code.proto (E11/E12): i valori
 * numerici sono un vincolo di contratto, perché E12/E14 li castano sul tipo
 * gRPC reale. Test runtime (non compila-time) per restare dentro il C11 dei
 * test e per documentare il vincolo in forma eseguibile. Passa già con lo stub
 * (verifica solo le costanti dell'enum, non la funzione). */
static void test_mirror_allineato_al_canone(void)
{
    TEST_ASSERT_EQUAL_INT(0, GEO_GRPC_OK);
    TEST_ASSERT_EQUAL_INT(3, GEO_GRPC_INVALID_ARGUMENT);
    TEST_ASSERT_EQUAL_INT(5, GEO_GRPC_NOT_FOUND);
    TEST_ASSERT_EQUAL_INT(8, GEO_GRPC_RESOURCE_EXHAUSTED);
    TEST_ASSERT_EQUAL_INT(9, GEO_GRPC_FAILED_PRECONDITION);
    TEST_ASSERT_EQUAL_INT(10, GEO_GRPC_ABORTED);
    TEST_ASSERT_EQUAL_INT(11, GEO_GRPC_OUT_OF_RANGE);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_mappa_tabella_a07);
    RUN_TEST(test_collasso_foreign_owner_su_not_found);
    RUN_TEST(test_messaggi_sicuri_allowlist);
    RUN_TEST(test_rifiuta_input_null);
    RUN_TEST(test_mirror_allineato_al_canone);
    return UNITY_END();
}
