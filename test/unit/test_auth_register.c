/*
 * Suite unit per la registrazione (nodo F05, coppia RED di F06).
 *
 * Contratto (A10, UC-01; geo_auth.h, geo_store.h):
 *  - una registrazione con credenziali valide crea l'utente: assegna un id
 *    opaco stabile non zero (geo_owner_id, A09), deriva l'hash PBKDF2 della
 *    password (F04) e persiste il record {id, username, password_hash} nel
 *    repository. Il repository non vede MAI la password in chiaro (D03/D14):
 *    riceve solo la stringa PHC come campo opaco.
 *  - la risposta della registrazione è SOLO l'id assegnato (RegisterResponse.
 *    user_id): nessun token alla registrazione (A10, il token arriva solo dal
 *    login, F07/F08). Il contratto di geo_auth_register non ha né un parametro
 *    di uscita token né uno store sessioni: l'assenza di token è garantita
 *    dalla forma della firma.
 *  - username duplicato -> GEO_ERR_CONFLICT (il confine gRPC lo mappa su
 *    ALREADY_EXISTS, A10/F06: limite dichiarato dell'anti-enumerazione);
 *  - username/password non validi o input NULL -> GEO_ERR_INVALID_ARG
 *    (INVALID_ARGUMENT al filo, A07). La validazione dello schema avviene PRIMA
 *    del controllo duplicato (F02): uno schema non valido vince sul duplicato.
 *  - il flusso completo: registrazione -> ritrovabile via find_by_username e
 *    find_by_id, con l'hash persistito che verifica contro la password
 *    (geo_auth_verify_password, F04) e rifiuta una password errata.
 *
 * Il layer testato è geo_auth_register (src/geo/geo_auth_register.c), il flusso
 * di account creation al livello servizio che gli adapter E09 lasciano
 * esplicitamente a F05/F06 (geo_contract_register valida solo schema e
 * univocità, non persiste). L'handler gRPC auth_register di F06 (E10,
 * geo_services.cpp) decomporrà la RegisterRequest e delegherà a questa
 * funzione, come auth_login (F08) compone i pezzi C del login. gRPC non è
 * ancora installato (installazione a B11, codegen a E14): il test è al livello
 * unit, contro il mirror C e la porta repository col backend fake (D03), come
 * le altre suite contract_* del ramo E.
 *
 * Stato RED atteso con lo stub di F05 (geo_auth_register che restituisce
 * sempre GEO_ERR_INVALID_ARG): falliscono per asserzione i test di accettazione
 * (Expected 0 Was 1: GEO_OK vs GEO_ERR_INVALID_ARG), il duplicato (Expected 9
 * Was 1: GEO_ERR_CONFLICT), l'id unico e il flusso completo. Passano già i test
 * di rifiuto schema e input NULL (lo stub rifiuta tutto, e il comportamento
 * richiesto è proprio il rifiuto). F06 implementa la funzione in place per
 * portare a verde accettazione, duplicato e flusso.
 *
 * Runner: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 * setUp/tearDown dichiarati prima di essere definiti per -Wmissing-prototypes
 * (STANDARD-C.md §2.2). Isolamento: ogni test apre uno store fresco (setUp) e
 * lo chiude (tearDown), nessuno stato condiviso. Count PBKDF2 basso (1000)
 * per i budget di A14; il default di produzione resta 600.000 (A10).
 */

#include "unity.h"
#include "geo_auth.h"   /* geo_auth_register, geo_auth_verify_password (F04) */
#include "geo_store.h"  /* geo_store, geo_store_user (porta D01) */

#include <string.h>     /* strlen, strncmp, strstr */

void setUp(void);
void tearDown(void);

static geo_store *store;

void setUp(void)
{
    store = geo_store_create(NULL);
    TEST_ASSERT_NOT_NULL(store);
}

void tearDown(void)
{
    geo_store_destroy(store);
}

/* ---------------------------------------------------------------- helper */

/* Registra un utente con count PBKDF2 basso (1000, A14): la sequenza esatta
 * che l'handler auth_register di F06 comporrà (delega a geo_auth_register).
 * La password è un C-string: byte e lunghezza derivano da strlen. */
static geo_status register_user(const char *username, const char *password,
                                geo_owner_id *out_id)
{
    return geo_auth_register(store, username,
                             (const unsigned char *)password, strlen(password),
                             1000u, out_id);
}

/* -------------------------------------------------------------- accettazione */

/* Registrazione con credenziali valide: l'utente è creato con un id opaco non
 * zero, ritrovabile per id (geo_store_user_find_by_id). Con lo stub fallisce
 * (Expected 0 Was 1: GEO_OK vs GEO_ERR_INVALID_ARG). */
static void test_register_crea_utente_con_id(void)
{
    geo_owner_id uid;
    geo_store_user by_id;
    geo_status st;

    TEST_ASSERT_EQUAL(GEO_OK, register_user("alice", "hunter2!", &uid));
    TEST_ASSERT_NOT_EQUAL_UINT64(0, uid.value);

    st = geo_store_user_find_by_id(store, uid, &by_id);
    TEST_ASSERT_EQUAL(GEO_OK, st);
    TEST_ASSERT_EQUAL_UINT64(uid.value, by_id.id.value);
    TEST_ASSERT_EQUAL_STRING("alice", by_id.username);
}

/* Il repository persiste l'hash PHC (prefisso pbkdf2-sha256), mai la password
 * in chiaro: password_hash != password e password non sottostringa dell'hash
 * (A10/D03, M1.5). Con lo stub fallisce sulla creazione (Expected 0 Was 1). */
static void test_register_persiste_hash_phc_non_password(void)
{
    geo_owner_id uid;
    geo_store_user by_name;
    const char *phc_prefix = "pbkdf2-sha256$";

    TEST_ASSERT_EQUAL(GEO_OK, register_user("alice", "hunter2!", &uid));
    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_find_by_username(store, "alice", &by_name));

    TEST_ASSERT_EQUAL(0, strncmp(by_name.password_hash, phc_prefix, strlen(phc_prefix)));
    TEST_ASSERT_NOT_EQUAL_STRING("hunter2!", by_name.password_hash);
    TEST_ASSERT_NULL(strstr(by_name.password_hash, "hunter2!"));
}

/* La registrazione risponde SOLO con l'id opaco (RegisterResponse.user_id),
 * non con un token (A10: il token arriva solo dal login, F07/F08). Il contratto
 * di geo_auth_register non ha né un parametro di uscita token né uno store
 * sessioni: l'assenza di token è garantita dalla forma della firma. L'id
 * restituito è il principal canonico (A09): lo stesso che find_by_username
 * risolve. */
static void test_register_risposta_e_solo_id_nessun_token(void)
{
    geo_owner_id uid;
    geo_store_user by_name;

    TEST_ASSERT_EQUAL(GEO_OK, register_user("alice", "hunter2!", &uid));
    TEST_ASSERT_NOT_EQUAL_UINT64(0, uid.value);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_find_by_username(store, "alice", &by_name));
    TEST_ASSERT_EQUAL_UINT64(uid.value, by_name.id.value);
}

/* Due registrazioni assegnano id diversi: l'id opaco è stabile e non riusato
 * (A10). Con lo stub fallisce sulla prima creazione (Expected 0 Was 1). */
static void test_register_id_unici_per_utenti_diversi(void)
{
    geo_owner_id alice;
    geo_owner_id bob;

    TEST_ASSERT_EQUAL(GEO_OK, register_user("alice", "hunter2!", &alice));
    TEST_ASSERT_EQUAL(GEO_OK, register_user("bob", "s3cret!!", &bob));
    TEST_ASSERT_NOT_EQUAL_UINT64(alice.value, bob.value);
}

/* ------------------------------------------------------------ duplicato */

/* Username duplicato alla registrazione: lo username è già nel repository, la
 * seconda registrazione è rifiutata con GEO_ERR_CONFLICT (il confine gRPC lo
 * mappa su ALREADY_EXISTS, A10/F06). Lo stato del repository è invariato: esiste
 * ancora un solo utente alice, con lo stesso id. Con lo stub fallisce
 * (Expected 0 Was 1 sulla prima creazione). */
static void test_register_username_duplicato(void)
{
    geo_owner_id uid;
    geo_store_user by_name;

    TEST_ASSERT_EQUAL(GEO_OK, register_user("alice", "hunter2!", &uid));

    TEST_ASSERT_EQUAL(GEO_ERR_CONFLICT, register_user("alice", "hunter2!", &uid));

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_find_by_username(store, "alice", &by_name));
    TEST_ASSERT_EQUAL_UINT64(uid.value, by_name.id.value);
}

/* --------------------------------------------------- rifiuti di schema */

/* Username fuori schema (A10, F01/F02): troppo corta (2), vuota (campo proto3
 * assente che collassa su ""), troppo lunga (33), con un carattere fuori
 * charset [a-z0-9_.-] (maiuscola, spazio, simbolo, non-ASCII): INVALID_ARGUMENT
 * al filo, GEO_ERR_INVALID_ARG qui. Con lo stub passa già (rifiuta tutto). */
static void test_register_rifiuta_username_non_valido(void)
{
    static const char *bad[] = {
        "ab",                                  /* 2 caratteri */
        "",                                    /* vuota = campo assente (proto3) */
        "abcdefghijklmnopqrstuvwxyz0123456",   /* 33 caratteri */
        "Alice",                               /* maiuscola fuori charset */
        "ali ce",                              /* spazio fuori charset */
        "alice!",                              /* simbolo fuori charset */
        "\xc3\xa0lice"                         /* non-ASCII (UTF-8 accentato) */
    };
    geo_owner_id uid;
    size_t i;

    for (i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
            geo_auth_register(store, bad[i],
                              (const unsigned char *)"hunter2!", strlen("hunter2!"),
                              1000u, &uid));
    }
}

/* Password fuori schema (A10): troppo corta (7 byte), troppo lunga (129 byte)
 * o NULL: INVALID_ARGUMENT al filo, GEO_ERR_INVALID_ARG qui. La lunghezza è in
 * byte, il contenuto non è ispezionato. Con lo stub passa già (rifiuta tutto). */
static void test_register_rifiuta_password_non_valida(void)
{
    unsigned char pwd129[GEO_AUTH_PASSWORD_MAX + 1];
    geo_owner_id uid;
    size_t i;

    for (i = 0; i < sizeof pwd129; ++i) {
        pwd129[i] = (unsigned char)('a' + (i % 26));
    }

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG, register_user("alice", "hunter2", &uid));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
        geo_auth_register(store, "alice", pwd129, sizeof pwd129, 1000u, &uid));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
        geo_auth_register(store, "alice", NULL, 8u, 1000u, &uid));
}

/* Payload NULL: store, username, password o out_user_id NULL -> GEO_ERR_INVALID_ARG
 * (errore di programmazione, STANDARD-C.md §4). Con lo stub passa già. */
static void test_register_rifiuta_input_null(void)
{
    static const unsigned char pwd[] = "hunter2!";
    geo_owner_id uid;

    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
        geo_auth_register(NULL, "alice", pwd, sizeof pwd - 1, 1000u, &uid));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
        geo_auth_register(store, NULL, pwd, sizeof pwd - 1, 1000u, &uid));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
        geo_auth_register(store, "alice", NULL, sizeof pwd - 1, 1000u, &uid));
    TEST_ASSERT_EQUAL(GEO_ERR_INVALID_ARG,
        geo_auth_register(store, "alice", pwd, sizeof pwd - 1, 1000u, NULL));
}

/* ------------------------------------------------------ flusso completo */

/* Il flusso completo (A10, UC-01): registrazione -> ritrovabile via
 * find_by_username e find_by_id, con lo stesso id opaco; l'hash persistito è
 * PBKDF2 vero (F04), quindi geo_auth_verify_password accetta la password e
 * rifiuta una errata (NOT_FOUND uniforme, anti-enumerazione A10). Con lo stub
 * fallisce sulla creazione (Expected 0 Was 1). */
static void test_register_flusso_completo_find_by_username_e_id(void)
{
    geo_owner_id uid;
    geo_store_user by_name;
    geo_store_user by_id;

    TEST_ASSERT_EQUAL(GEO_OK, register_user("alice", "hunter2!", &uid));

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_find_by_username(store, "alice", &by_name));
    TEST_ASSERT_EQUAL_UINT64(uid.value, by_name.id.value);
    TEST_ASSERT_EQUAL_STRING("alice", by_name.username);

    TEST_ASSERT_EQUAL(GEO_OK, geo_store_user_find_by_id(store, uid, &by_id));
    TEST_ASSERT_EQUAL_UINT64(uid.value, by_id.id.value);
    TEST_ASSERT_EQUAL_STRING("alice", by_id.username);

    TEST_ASSERT_EQUAL(GEO_OK,
        geo_auth_verify_password(by_name.password_hash,
                                 (const unsigned char *)"hunter2!",
                                 strlen("hunter2!")));
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
        geo_auth_verify_password(by_name.password_hash,
                                 (const unsigned char *)"wrongpass",
                                 strlen("wrongpass")));
}

/* ------------------------------------------------------------ runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_register_crea_utente_con_id);
    RUN_TEST(test_register_persiste_hash_phc_non_password);
    RUN_TEST(test_register_risposta_e_solo_id_nessun_token);
    RUN_TEST(test_register_id_unici_per_utenti_diversi);
    RUN_TEST(test_register_username_duplicato);
    RUN_TEST(test_register_rifiuta_username_non_valido);
    RUN_TEST(test_register_rifiuta_password_non_valida);
    RUN_TEST(test_register_rifiuta_input_null);
    RUN_TEST(test_register_flusso_completo_find_by_username_e_id);
    return UNITY_END();
}
