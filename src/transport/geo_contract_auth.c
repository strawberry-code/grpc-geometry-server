#include "geo_contract_auth.h"
#include "geo_auth.h" /* geo_auth_verify_password (F04), GEO_AUTH_ITERATIONS_DEFAULT */

#include <stddef.h>  /* size_t */
#include <stdio.h>   /* snprintf (PHC fittizio, anti-enumerazione A10) */

/*
 * Adapter schema -> layer auth per il contratto credenziali (E09, GREEN di E08).
 *
 * Ripartizione dei controlli (deciso in E08, coerente con A10 e F01):
 *  - qui, al confine, la validazione di puro schema che il mirror C aggiunge al
 *    layer auth: lo username è delegato a geo_auth_validate_username (F02, fonte
 *    unica del predicato 3..32 [a-z0-9_.-]), i payload NULL e la password con
 *    lunghezza fuori [GEO_CONTRACT_PASSWORD_MIN, GEO_CONTRACT_PASSWORD_MAX]
 *    restano qui. La validazione avviene prima di toccare il repository: uno
 *    schema non valido vince su duplicato e su credenziali non valide
 *    (INVALID_ARG, non CONFLICT/NOT_FOUND);
 *  - l'univocità dello username alla registrazione è verificata contro la porta
 *    repository (geo_store, A10): il fake di D03 o il mapping SQLite di D14
 *    restituiscono CONFLICT su username duplicato; qui si traduce la presenza di
 *    un utente già registrato in GEO_ERR_CONFLICT (il confine gRPC lo mappa su
 *    ALREADY_EXISTS, A10/F06);
 *  - la verifica delle credenziali al login è la derivazione PBKDF2 di F04
 *    (geo_auth_verify_password) sul campo password_hash PHC del record, che F04
 *    ha sostituito al confronto placeholder di E08/E09. La risposta per
 *    credenziali non valide è NOT_FOUND UNIFORME (anti-enumerazione A10): lo
 *    stesso status per username inesistente e password errata;
 *  - per lo username inesistente il login esegue comunque una PBKDF2 fittizia
 *    (derivazione a costo pari al default di produzione, salt costante a zero:
 *    vedi fake_pbkdf2) PRIMA di rispondere: la parità di tempo del rifiuto con
 *    "utente noto, password errata" (A10 M2.4) impedisce di enumerare gli
 *    username dal tempo di risposta.
 *
 * La registrazione non persiste (nessun insert): è la validazione dello schema e
 * dell'univocità al confine; id, derivazione PBKDF2 e insert sono del servizio
 * F05/F06. Lo stato dei parametri di uscita su errore non è specificato
 * (STANDARD-C.md §4.3).
 */

/* Validazione della password al confine (A10): non NULL e lunghezza in byte in
 * [GEO_CONTRACT_PASSWORD_MIN, GEO_CONTRACT_PASSWORD_MAX]. Il contenuto non è
 * mai ispezionato: bytes proto3, ogni byte è ammesso (A10). */
static geo_status validate_password(const unsigned char *password, size_t password_len)
{
    if (password == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (password_len < GEO_CONTRACT_PASSWORD_MIN ||
        password_len > GEO_CONTRACT_PASSWORD_MAX) {
        return GEO_ERR_INVALID_ARG;
    }
    return GEO_OK;
}

/*
 * PBKDF2 fittizia anti-enumerazione (A10 M2.4, livello 3 dell'anti-enumerazione
 * di A10, portata qui da F04/F08 come previsto da E09).
 *
 * Esegue una derivazione PBKDF2 a costo pari al default di produzione
 * (GEO_AUTH_ITERATIONS_DEFAULT) contro un PHC fittizio a salt costante zero:
 * il tempo del rifiuto per "username inesistente" non rivela se l'utente esiste,
 * perché è lo stesso lavoro di "utente noto, password errata" (che deriva al
 * count del PHC salvato, in produzione il default). Il derivato di qualsiasi
 * password non corrisponderà mai all'hash a zero, quindi geo_auth_verify_password
 * restituisce NOT_FOUND: qui il risultato è ignorato, conta solo il lavoro.
 *
 * Il PHC fittizio non è una credenziale: salt e hash a zero sono costanti di
 * anti-enumerazione, mai usati per verificare un accesso reale. Nei test gli
 * utenti reali sono seminati con count basso (A14), quindi questa derivazione a
 * 600k domina il tempo dei test di login su username inesistenti: è il costo
 * intenzionale del vincolo di design (parità di tempo di produzione), non un
 * rallentamento accidentale.
 */
#define GEO_LOGIN_FAKE_SALT_B64 "AAAAAAAAAAAAAAAAAAAAAA==" /* 16 byte a zero, base64 */
#define GEO_LOGIN_FAKE_HASH_B64 "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=" /* 32 byte a zero */

static void fake_pbkdf2(const unsigned char *password, size_t password_len)
{
    char dummy_phc[GEO_AUTH_PHC_MAX + 1];
    int written;

    written = snprintf(dummy_phc, sizeof dummy_phc, "%s$%u$%s$%s",
                       GEO_AUTH_PHC_ALGO, (unsigned)GEO_AUTH_ITERATIONS_DEFAULT,
                       GEO_LOGIN_FAKE_SALT_B64, GEO_LOGIN_FAKE_HASH_B64);
    if (written < 0 || (size_t)written >= sizeof dummy_phc) {
        return; /* irraggiungibile: 91 char < cap 128; guardia per -Wformat */
    }
    (void)geo_auth_verify_password(dummy_phc, password, password_len);
}

geo_status geo_contract_register(const geo_contract_register_request *req,
                                 geo_store *store)
{
    geo_store_user existing;
    geo_status st;

    if (req == NULL || store == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    st = geo_auth_validate_username(req->username);
    if (st != GEO_OK) {
        return st;
    }
    st = validate_password(req->password, req->password_len);
    if (st != GEO_OK) {
        return st;
    }

    /* Univocità dello username (A10): un utente già registrato con lo stesso
     * nome è CONFLICT (il confine gRPC lo mappa su ALREADY_EXISTS, A10/F06).
     * NOT_FOUND qui significa nome libero: la registrazione vera (id, PBKDF2,
     * insert) è del servizio F05/F06, questo adapter valida schema e univocità. */
    st = geo_store_user_find_by_username(store, req->username, &existing);
    if (st == GEO_OK) {
        return GEO_ERR_CONFLICT;
    }
    if (st == GEO_ERR_NOT_FOUND) {
        return GEO_OK;
    }
    return st;
}

geo_status geo_contract_login(const geo_contract_login_request *req,
                              geo_store *store)
{
    geo_store_user user;
    geo_status st;

    if (req == NULL || store == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    st = geo_auth_validate_username(req->username);
    if (st != GEO_OK) {
        return st;
    }
    st = validate_password(req->password, req->password_len);
    if (st != GEO_OK) {
        return st;
    }

    st = geo_store_user_find_by_username(store, req->username, &user);
    if (st == GEO_ERR_NOT_FOUND) {
        /* Username inesistente: PBKDF2 fittizia per la parità di tempo con il
         * caso "utente noto, password errata" (A10 M2.4), poi NOT_FOUND uniforme
         * (anti-enumerazione A10): la risposta non rivela se l'utente esiste. */
        fake_pbkdf2(req->password, req->password_len);
        return GEO_ERR_NOT_FOUND;
    }
    if (st != GEO_OK) {
        return st;
    }

    /* Verifica PBKDF2 di F04 sul campo password_hash PHC del record. Un fallimento
     * (password errata, o hash salvato non verificabile) produce lo STESSO status
     * dello username inesistente: il campo salvato non è controllabile dal
     * chiamante, quindi nessuna distinzione osservabile (A10, M2.4). */
    st = geo_auth_verify_password(user.password_hash, req->password, req->password_len);
    if (st != GEO_OK) {
        return GEO_ERR_NOT_FOUND;
    }
    return GEO_OK;
}
