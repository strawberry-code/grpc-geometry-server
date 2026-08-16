#ifndef GEO_CONTRACT_AUTH_H
#define GEO_CONTRACT_AUTH_H

#include "geo_common.h" /* geo_status: catalogo errori di dominio (A07) */
#include "geo_store.h"  /* geo_store: porta repository (D01), record utente (A10) */

#include <stddef.h>     /* size_t */

/*
 * Mirror C dei messaggi RegisterRequest e LoginRequest di auth.proto (package
 * geometry.v1). È la forma in cui lo schema credenziali è testabile senza protoc
 * (non ancora installato: installazione a B11, generazione a E14): il campo
 * string username proto3 diventa un puntatore const ("" = campo assente, che in
 * proto3 collassa sulla stringa vuota), il campo bytes password diventa un
 * puntatore ai byte grezzi più la lunghezza esplicita.
 *
 * Header definitivo dell'adapter (E09), migrato da test/unit/geo_contract_auth.h
 * dove era scaffolding di test (la collocazione in src/ era decisione di E09,
 * lo stesso pattern di E03/E05/E07): qui vivono gli adapter schema -> layer
 * auth che la suite contract_auth consuma. Lo stub test/unit/stub_contract_auth.c
 * resta su disco come scaffolding di test, fuori dal build (pattern D02/D03).
 *
 * Semantica del "mancante" (deciso in E08, coerente con E02/E04/E06):
 *  - username è una string proto3 senza presenza: il campo assente collassa su
 *    "" (vuota). La username vuota, oltre il massimo di 32 caratteri, o con un
 *    carattere fuori charset [a-z0-9_.-] è un rifiuto (A10, F01):
 *    INVALID_ARGUMENT al filo, GEO_ERR_INVALID_ARG qui. Il predicato è delegato
 *    a geo_auth_validate_username (F02): la fonte unica dei limiti e del charset
 *    è geo_auth.h (GEO_AUTH_USERNAME_MIN/MAX).
 *  - password è un bytes proto3: la lunghezza è in byte e ogni byte è ammesso
 *    (A10: niente regole di composizione). La password fuori [8,128] byte è un
 *    rifiuto (A10); il contenuto non è mai ispezionato.
 *  - l'id utente (RegisterResponse.UserId) e il token (LoginResponse.token) NON
 *    sono nel contratto dello schema: sono prodotti dal servizio auth (F05-F08)
 *    dopo la validazione. Qui l'esito è lo stato di dominio.
 */

/* Limiti dello schema credenziali (A10): password 8..128 byte, ogni byte
 * ammesso. Il limite username (3..32 [a-z0-9_.-]) non ha costanti qui: la
 * validazione è delegata a geo_auth_validate_username (F02) e la fonte unica è
 * geo_auth.h (GEO_AUTH_USERNAME_MIN/MAX). GEO_STORE_USERNAME_MAX (geo_store.h,
 * 32) allinea il buffer del record utente allo stesso limite. */
#define GEO_CONTRACT_PASSWORD_MIN 8
#define GEO_CONTRACT_PASSWORD_MAX 128

/*
 * Mirror C di RegisterRequest (auth.proto): username (string proto3) e password
 * (bytes proto3). La password è un puntatore ai byte grezzi: il layer auth non
 * la ispeziona mai oltre la lunghezza (F03/F04 la derivano in hash, A10).
 */
typedef struct geo_contract_register_request {
    const char *username;            /* 3..32 [a-z0-9_.-]; "" o NULL = assente (INVALID_ARG) */
    const unsigned char *password;   /* 8..128 byte; ogni byte ammesso (A10) */
    size_t password_len;             /* lunghezza in byte della password */
} geo_contract_register_request;

/* Mirror C di LoginRequest (auth.proto): stessa forma di RegisterRequest. La
 * password errata e lo username inesistente sono indistinguibili (stesso
 * geo_status, anti-enumerazione A10): UNAUTHENTICATED al filo, GEO_ERR_NOT_FOUND
 * uniforme qui. */
typedef struct geo_contract_login_request {
    const char *username;
    const unsigned char *password;
    size_t password_len;
} geo_contract_login_request;

/*
 * Adapter contratto -> layer auth per la registrazione (E09).
 * Valida lo schema credenziali al confine e verifica l'univocità dello username
 * nel repository (porta geo_store, A10):
 *  - req o store NULL -> GEO_ERR_INVALID_ARG;
 *  - username NULL, vuota, più corta di 3 o più lunga di 32 caratteri, o con un
 *    carattere fuori [a-z0-9_.-] -> GEO_ERR_INVALID_ARG (A10, F01; validazione
 *    delegata a geo_auth_validate_username, F02);
 *  - password NULL o con password_len fuori [GEO_CONTRACT_PASSWORD_MIN,
 *    GEO_CONTRACT_PASSWORD_MAX] -> GEO_ERR_INVALID_ARG (A10; la lunghezza è in
 *    byte, il contenuto non è ispezionato);
 *  - username già registrato nel repository -> GEO_ERR_CONFLICT: il confine gRPC
 *    lo mappa su ALREADY_EXISTS (A10/F06, limite dichiarato dell'anti-enumerazione:
 *    la registrazione rivela i duplicati, il login no);
 *  - su successo (schema valido e username libero) -> GEO_OK. La registrazione
 *    vera (assegnazione id, derivazione PBKDF2, insert nel repository) è del
 *    servizio F05/F06: questo adapter è la validazione dello schema al confine.
 * La validazione dello schema avviene prima del controllo duplicato: uno schema
 * non valido vince sul duplicato (INVALID_ARG, non CONFLICT). Lo stato del
 * repository su errore non è specificato (STANDARD-C.md §4.3).
 */
geo_status geo_contract_register(const geo_contract_register_request *req,
                                 geo_store *store);

/*
 * Adapter contratto -> layer auth per il login (E09).
 * Valida lo schema credenziali al confine e verifica le credenziali in modo
 * uniforme (anti-enumerazione, A10):
 *  - req o store NULL -> GEO_ERR_INVALID_ARG;
 *  - username o password fuori schema (stesse regole di register) ->
 *    GEO_ERR_INVALID_ARG;
 *  - credenziali non valide -> GEO_ERR_NOT_FOUND UNIFORME, sia per username
 *    inesistente sia per password errata: il confine gRPC mappa su UNAUTHENTICATED
 *    (A10, A07: UNAUTHENTICATED è di solo confine, il dominio non la conosce).
 *    La verifica della password è un confronto a tempo costante fra i byte
 *    presentati e il campo password_hash del record (placeholder E08/E09: nel
 *    test il campo contiene la password attesa; F04/F08 lo sostituiscono con la
 *    derivazione PBKDF2 e la PBKDF2 fittizia anti-enumerazione);
 *  - su successo (username esistente e password corrispondente) -> GEO_OK.
 *    Il token opaco (LoginResponse.token, F08) non è di questo adapter: qui
 *    l'esito è la validità delle credenziali.
 */
geo_status geo_contract_login(const geo_contract_login_request *req,
                              geo_store *store);

#endif /* GEO_CONTRACT_AUTH_H */
