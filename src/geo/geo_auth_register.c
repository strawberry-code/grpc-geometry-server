#include "geo_auth.h"
#include "geo_store.h"

#include <string.h> /* memset, memcpy, strlen */

/*
 * Implementazione del flusso di registrazione (nodo F06, coppia GREEN di F05).
 *
 * geo_auth_register è il flusso completo di account creation al livello
 * servizio (A10, UC-01): la parte che gli adapter E09 lasciano a F05/F06
 * (geo_contract_register valida solo schema e univocità, non persiste). Ordine
 * fisso dei controlli (A10/F02): validazione dello schema PRIMA del repository,
 * così uno schema non valido vince sul duplicato (INVALID_ARG, non CONFLICT);
 * poi l'univocità dello username (geo_store_user_find_by_username, CONFLICT su
 * duplicato); poi l'assegnazione dell'id opaco, la derivazione PBKDF2 (F04) e
 * l'insert del record {id, username, password_hash}. Il repository non vede mai
 * la password in chiaro (D03/D14): riceve solo la stringa PHC come campo opaco.
 *
 * Scelte deliberate:
 *  - Assegnazione dell'id opaco (A09/A10): contatore di processo a linkage
 *    interno (parte da 1, mai riusato, non zero). Il dominio è a thread singolo
 *    (STANDARD-C.md §1: la concorrenza vive al confine C++ di B07), quindi il
 *    contatore non richiede lock. Nota di durabilità: il contatore non persiste
 *    con lo store; con il backend SQLite su file, una riapertura dello store
 *    dopo registrazioni precedenti riparte da 1 e potrebbe collidere con id
 *    persistiti (il mapping SQLite impone id PRIMARY KEY). Nel MVP il server
 *    crea lo store a ogni processo (B07/E14), quindi la collisione non si
 *    presenta; la persistenza degli id oltre il processo è fuori scope (debito
 *    dichiarato in F06).
 *  - La validazione dello schema ripercorre quella dell'adapter
 *    geo_contract_register (stessi predicati, fonte unica username in
 *    geo_auth_validate_username): è il costo del layer (il dominio non può
 *    chiamare l'adapter senza un ciclo di dipendenze), non una deriva di regole.
 *
 * Il modulo vive in un file separato da geo_auth.c perché riferisce i simboli
 * della porta repository (geo_store_*), che il target geo risolve al link solo
 * dove il backend è presente (test con geo::store_fake, server con
 * geo::store_sqlite): isolandolo in un proprio translation unit, i consumer
 * che non chiamano geo_auth_register non ne trascinano le dipendenze store.
 */

/* Contatore dell'id opaco (A10): parte da 1, mai riusato, non zero. Il dominio
 * è a thread singolo, quindi nessun lock (STANDARD-C.md §1). */
static uint64_t geo_auth_next_user_id = 1;

geo_status geo_auth_register(geo_store *store,
                             const char *username,
                             const unsigned char *password,
                             size_t password_len,
                             uint32_t iterations,
                             geo_owner_id *out_user_id)
{
    geo_store_user existing;
    geo_store_user inserted;
    geo_store_user record;
    geo_status st;
    size_t ulen;

    if (store == NULL || out_user_id == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    /* Validazione dello schema PRIMA del repository (A10/F02): username via la
     * fonte unica geo_auth_validate_username (3..32 [a-z0-9_.-], NULL incluso),
     * password per lunghezza in byte [GEO_AUTH_PASSWORD_MIN,
     * GEO_AUTH_PASSWORD_MAX], contenuto mai ispezionato. Uno schema non valido
     * vince sul duplicato (INVALID_ARG, non CONFLICT). */
    st = geo_auth_validate_username(username);
    if (st != GEO_OK) {
        return st;
    }
    if (password == NULL ||
        password_len < GEO_AUTH_PASSWORD_MIN ||
        password_len > GEO_AUTH_PASSWORD_MAX) {
        return GEO_ERR_INVALID_ARG;
    }

    /* Univocità dello username (A10): un utente già registrato è CONFLICT (il
     * confine gRPC lo mappa su ALREADY_EXISTS, A10/F06; limite dichiarato
     * dell'anti-enumerazione: la registrazione rivela i duplicati, il login no).
     * NOT_FOUND = nome libero: si procede. Un altro status (errore di backend)
     * risale senza essere inghiottito. */
    st = geo_store_user_find_by_username(store, username, &existing);
    if (st == GEO_OK) {
        return GEO_ERR_CONFLICT;
    }
    if (st != GEO_ERR_NOT_FOUND) {
        return st;
    }

    /* Record da persistere: {id, username, password_hash}. L'id opaco è il
     * contatore; l'hash PHC (F04) è derivato direttamente nel campo del record
     * (buffer GEO_STORE_USER_HASH_MAX + 1 >= GEO_AUTH_PHC_MAX + 1). La password
     * in chiaro non tocca mai il repository (D03/D14). */
    memset(&record, 0, sizeof record);
    record.id.value = geo_auth_next_user_id;
    ulen = strlen(username);
    memcpy(record.username, username, ulen);
    record.username[ulen] = '\0';

    st = geo_auth_hash_password(password, password_len, iterations,
                                record.password_hash, sizeof record.password_hash);
    if (st != GEO_OK) {
        return st;
    }

    st = geo_store_user_insert(store, &record, &inserted);
    if (st != GEO_OK) {
        return st;
    }
    ++geo_auth_next_user_id;

    /* Risposta solo-id (A10, RegisterResponse.user_id): l'id del record
     * persistito è il principal canonico, quello che find_by_username/id
     * risolveranno (test_register_risposta_e_solo_id_nessun_token). */
    *out_user_id = inserted.id;
    return GEO_OK;
}
