#ifndef GEO_AUTH_H
#define GEO_AUTH_H

#include "geo_common.h"  /* geo_status (A07), geo_owner_id (A09) */
#include "geo_store.h"   /* geo_store: porta repository (D01), per la registrazione F05/F06 */

#include <stddef.h>      /* size_t */
#include <stdint.h>      /* uint32_t */

/*
 * Hash e verifica password del layer auth (A10, ramo F; coppia F03/F04).
 *
 * Contratto A10: PBKDF2-HMAC-SHA256 via libcrypto (openssl@3, autorizzato in
 * A13 come transitivo di grpc), salt casuale 16 byte per utente (arc4random_buf),
 * 600.000 iterazioni di default (OWASP 2023), stringa PHC autoconsistente
 * "pbkdf2-sha256$<iterazioni>$<salt_b64>$<hash_b64>". Il repository (geo_store,
 * D03/D14) non vede mai la password in chiaro: riceve solo questa stringa,
 * come campo opaco (geo_store.h). La password è un bytes proto3: ogni byte è
 * ammesso, il contenuto non è mai ispezionato (A10, E08).
 *
 * Casi ostili coperti (A15):
 *  - M1.5: password fuori [8,128] byte -> GEO_ERR_INVALID_ARG, contenuto mai
 *    ispezionato;
 *  - M2.4: la verifica confronta il derivato (32 byte, lunghezza fissa) a tempo
 *    costante (CRYPTO_memcmp), senza ramo dipendente dal segreto. Vincolo di
 *    design: il test lo rende visibile solo indirettamente (round-trip), la
 *    garanzia sta nel contratto di implementazione (F04);
 *  - M3.1: PBKDF2 con 600k iterazioni attenua il brute-force; il costo va nel
 *    tempo di derivazione, non nel confronto.
 *
 * La verifica restituisce GEO_ERR_NOT_FOUND per password errata, lo STESSO
 * status che il layer login usa per username inesistente (anti-enumerazione
 * A10, E09/F08): il servizio auth non distingue i due casi verso il client.
 * Un PHC malformato (campo mancante, iterazioni non numeriche o a zero, salt o
 * hash di lunghezza decodificata diversa da quella attesa) è GEO_ERR_INVALID_ARG.
 */

/* Limiti della password (A10, allineati a GEO_CONTRACT_PASSWORD_MIN/MAX di
 * geo_contract_auth.h): 8..128 byte, ogni byte ammesso. */
#define GEO_AUTH_PASSWORD_MIN 8
#define GEO_AUTH_PASSWORD_MAX 128

/* Limiti dello username (A10): 3..32 caratteri del charset [a-z0-9_.-], solo
 * minuscolo (niente normalizzazione del caso: le maiuscole sono un rifiuto, non
 * un fold). Fonte unica dello schema: l'adapter contract (geo_contract_auth.c)
 * e il servizio F05 vi delegano via geo_auth_validate_username. */
#define GEO_AUTH_USERNAME_MIN 3
#define GEO_AUTH_USERNAME_MAX 32

/* A10: salt casuale 16 byte per utente. */
#define GEO_AUTH_SALT_BYTES 16

/* A10: derivato PBKDF2-HMAC-SHA256, 32 byte (SHA-256). */
#define GEO_AUTH_HASH_BYTES 32

/* A10: 600.000 iterazioni di default (raccomandazione OWASP 2023). I test
 * passano un count basso per rispettare i budget temporali di A14. */
#define GEO_AUTH_ITERATIONS_DEFAULT 600000u

/*
 * Cap della stringa PHC, terminatore escluso. Budget massimo del formato
 * "pbkdf2-sha256$<iter>$<salt_b64>$<hash_b64>": prefisso 14 char + '$' +
 * iterazioni fino a 10 cifre (uint32_t) + '$' + salt base64 24 char + '$' +
 * hash base64 44 char = 95 + NUL. 128 lascia margine; il campo opaco del
 * repository geo_store.h ne riserva 256, quindi la stringa ci sta sempre.
 */
#define GEO_AUTH_PHC_MAX 128

/* Prefisso algoritmo della stringa PHC (A10). */
#define GEO_AUTH_PHC_ALGO "pbkdf2-sha256"

/*
 * Deriva l'hash PBKDF2-HMAC-SHA256 della password e lo scrive in phc_out come
 * stringa PHC autoconsistente: "pbkdf2-sha256$<iterazioni>$<salt_b64>$<hash_b64>",
 * con salt casuale da 16 byte (arc4random_buf) e derivato da 32 byte, codificati
 * in base64 (RFC 4648). phc_out deve puntare a un buffer di almeno phc_cap byte.
 *
 * Parametri:
 *  - password/password_len: la password (bytes proto3). password non deve essere
 *    NULL e password_len deve stare in [GEO_AUTH_PASSWORD_MIN,
 *    GEO_AUTH_PASSWORD_MAX]: altrimenti GEO_ERR_INVALID_ARG. Il contenuto non è
 *    mai ispezionato (A10).
 *  - iterations: conteggio di iterazioni PBKDF2, deve essere > 0 (0 renderebbe
 *    la derivazione invalida). La registrazione (F06) passa
 *    GEO_AUTH_ITERATIONS_DEFAULT; i test passano un count basso.
 *  - phc_out/phc_cap: buffer di uscita. phc_out non deve essere NULL e phc_cap
 *    deve essere almeno GEO_AUTH_PHC_MAX + 1: altrimenti GEO_ERR_INVALID_ARG.
 *
 * GEO_OK su successo; lo stato del buffer su errore non è specificato
 * (STANDARD-C.md §4.3). Ogni chiamata genera un salt nuovo: due hash della
 * stessa password differiscono (salt per utente, A10).
 */
geo_status geo_auth_hash_password(const unsigned char *password, size_t password_len,
                                  uint32_t iterations,
                                  char *phc_out, size_t phc_cap);

/*
 * Verifica una password contro una stringa PHC prodotta da geo_auth_hash_password.
 * Deriva PBKDF2-HMAC-SHA256 dalla password presentata con salt e iterazioni
 * EMBEDDED nella stringa, poi confronta il derivato con l'hash salvato a tempo
 * costante (CRYPTO_memcmp, M2.4): il tempo non rivela dove differiscono i byte.
 *
 * GEO_OK se la password corrisponde; GEO_ERR_NOT_FOUND se non corrisponde
 * (status uniforme dell'anti-enumerazione A10); GEO_ERR_INVALID_ARG se phc o
 * password sono NULL, se password_len è fuori [GEO_AUTH_PASSWORD_MIN,
 * GEO_AUTH_PASSWORD_MAX], o se la stringa PHC non è valida (prefisso errato,
 * campo mancante, iterazioni non numeriche o a zero, salt o hash con lunghezza
 * decodificata diversa da GEO_AUTH_SALT_BYTES/GEO_AUTH_HASH_BYTES).
 */
geo_status geo_auth_verify_password(const char *phc,
                                    const unsigned char *password, size_t password_len);

/*
 * Valida lo username al confine del layer auth (A10, A15 M1.4): validazione di
 * puro schema, senza toccare il repository (nessun parametro store).
 *
 * Contratto: username non deve essere NULL e deve avere lunghezza in
 * [GEO_AUTH_USERNAME_MIN, GEO_AUTH_USERNAME_MAX] (3..32), con ogni carattere nel
 * charset [a-z0-9_.-]. Solo minuscolo: le maiuscole non sono normalizzate, sono
 * un rifiuto (A10: niente normalizzazione del caso). Il campo string proto3
 * assente collassa su "" (vuota, E08): anche la vuota è un rifiuto.
 *
 * GEO_OK su username valido; GEO_ERR_INVALID_ARG altrimenti (INVALID_ARGUMENT al
 * filo, A07). Il chiamante (adapter geo_contract_register/login, o il servizio
 * F05) invoca questa validazione PRIMA di toccare lo store: uno schema non
 * valido vince su duplicato e su credenziali non valide (INVALID_ARG, non
 * CONFLICT/NOT_FOUND).
 */
geo_status geo_auth_validate_username(const char *username);

/*
 * Registra un nuovo account (A10, UC-01; coppia F05/F06).
 *
 * È il flusso completo di registrazione al livello servizio, la parte che gli
 * adapter E09 lasciano esplicitamente a F05/F06 (geo_contract_register valida
 * solo schema e univocità, non persiste): valida lo schema delle credenziali,
 * verifica l'univocità dello username, assegna l'id opaco (geo_owner_id, A09),
 * deriva l'hash PBKDF2 della password (geo_auth_hash_password, F04) e persiste
 * il record utente nel repository. La risposta è SOLO l'id assegnato
 * (RegisterResponse.user_id): nessun token alla registrazione (A10).
 *
 * Parametri:
 *  - store: la porta repository (geo_store.h, D01). Non deve essere NULL. Su
 *    successo il record {id, username, password_hash} è persistito; il
 *    repository non vede mai la password in chiaro (D03/D14), riceve solo la
 *    stringa PHC come campo opaco.
 *  - username: 3..32 caratteri del charset [a-z0-9_.-] (A10, F01/F02), validato
 *    con geo_auth_validate_username PRIMA di toccare lo store: uno schema non
 *    valido vince su duplicato (INVALID_ARG, non CONFLICT). NULL o fuori schema
 *    -> GEO_ERR_INVALID_ARG.
 *  - password/password_len: la password (bytes proto3), 8..128 byte, contenuto
 *    mai ispezionato (A10). NULL o fuori range -> GEO_ERR_INVALID_ARG.
 *  - iterations: count PBKDF2 per l'hash (F04). La registrazione di produzione
 *    passa GEO_AUTH_ITERATIONS_DEFAULT; i test passano un count basso (A14).
 *  - out_user_id: l'id opaco assegnato (RegisterResponse.user_id, A10). Non
 *    deve essere NULL.
 *
 * GEO_OK su successo e *out_user_id = id assegnato; GEO_ERR_CONFLICT se lo
 * username è già registrato (il confine gRPC lo mappa su ALREADY_EXISTS,
 * A10/F06: limite dichiarato dell'anti-enumerazione, la registrazione rivela i
 * duplicati, il login no); GEO_ERR_INVALID_ARG su input NULL o schema non
 * valido. Lo stato del repository su errore non è specificato (STANDARD-C.md
 * §4.3).
 */
geo_status geo_auth_register(geo_store *store,
                             const char *username,
                             const unsigned char *password,
                             size_t password_len,
                             uint32_t iterations,
                             geo_owner_id *out_user_id);

#endif /* GEO_AUTH_H */
