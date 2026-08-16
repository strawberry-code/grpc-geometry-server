#ifndef GEO_SESSION_H
#define GEO_SESSION_H

#include "geo_common.h"  /* geo_status (A07), geo_owner_id (A09) */

#include <stddef.h>      /* size_t */
#include <time.h>        /* time_t: orologio del TTL (A10) */

/*
 * Store sessioni/token del layer auth (A10, ramo F; coppia F07/F08).
 *
 * Contratto A10: token opachi da 32 byte casuali (256 bit) generati con
 * arc4random_buf e codificati in hex minuscolo (64 caratteri), mappati in uno
 * store in memoria a {user_id, expires_at} con TTL fisso di 24 ore. I token non
 * sono persistiti: muoiono per scadenza o per riavvio del server (UC-18, A10);
 * nessun logout o revoca nel MVP (A10/A02), quindi nessuna funzione di revoca.
 *
 * L'orologio è un parametro esplicito (time_t now) sia in issue sia in validate:
 * il chiamante reale (auth_login di F08, l'interceptor F10) passa time(NULL);
 * i test passano valori controllati per verificare la scadenza (A15 O3.1) senza
 * aspettare 24 ore. Nessuno stato globale, nessun orologio nascosto: la coppia
 * issue/validate è deterministica rispetto a now.
 *
 * Casi ostili coperti (A15):
 *  - M3.2: token assente, malformato, sconosciuto o scaduto -> rifiuto uniforme
 *    GEO_ERR_NOT_FOUND (UNAUTHENTICATED al filo, A10/A07), nessuna operazione
 *    eseguita (invariante X3 di A15);
 *  - O3.1: token oltre il TTL di 24h -> GEO_ERR_NOT_FOUND uniforme;
 *  - M3.3: un token rubato è accettato fino al TTL o al riavvio (limite
 *    dichiarato A10, nessuna revoca nel MVP).
 * I puntatori NULL (sess, token, out, buffer di uscita) sono errori di
 * programmazione: GEO_ERR_INVALID_ARG, coerente col resto del dominio
 * (STANDARD-C.md §4). Lo stato dei parametri di uscita su errore non è
 * specificato.
 */

/* Forma del token (A10): 32 byte casuali, hex minuscolo -> 64 caratteri + NUL. */
#define GEO_SESSION_TOKEN_HEX_LEN 64
#define GEO_SESSION_TOKEN_BUF_LEN (GEO_SESSION_TOKEN_HEX_LEN + 1)

/* TTL fisso (A10): 24 ore in secondi. issue calcola expires_at = now + TTL;
 * validate rifiuta quando now >= expires_at. */
#define GEO_SESSION_TTL_SECONDS (24 * 60 * 60)

/* Handle opaco dello store sessioni in memoria (A10): mappa token -> {user_id,
 * expires_at}. Il chiamante non ne vede mai la struttura; non è persistito. */
typedef struct geo_session geo_session;

/*
 * Apre uno store sessioni vuoto. Restituisce l'handle, oppure NULL se
 * l'allocazione fallisce. Il chiamante rilascia l'handle con geo_session_destroy.
 */
geo_session *geo_session_create(void);

/* Chiude lo store e rilascia ogni risorsa. sess non deve essere NULL. */
void geo_session_destroy(geo_session *sess);

/*
 * Emette un token opaco per user_id (A10): genera 32 byte casuali con
 * arc4random_buf, li codifica in hex minuscolo in token_out (64 caratteri,
 * terminato), e registra nello store {user_id, expires_at = now +
 * GEO_SESSION_TTL_SECONDS}.
 *
 * GEO_OK su successo; GEO_ERR_INVALID_ARG se sess o token_out sono NULL o se
 * token_cap è minore di GEO_SESSION_TOKEN_BUF_LEN; GEO_ERR_CAPACITY se lo store
 * è pieno di voci vive (cap MVP, GEO_SESSION_MAX nel .c: uno slot scaduto si
 * riusa prima di dichiarare piena la tabella). Due emissioni successive
 * producono token diversi (randomicità fresca): il login ripetuto dello stesso
 * utente non riusa la stessa sessione.
 */
geo_status geo_session_issue(geo_session *sess, geo_owner_id user_id, time_t now,
                             char *token_out, size_t token_cap);

/*
 * Valida un token presentato (A10, F10): lo risolve nello store e verifica la
 * scadenza. GEO_OK e *out_user_id = user_id se il token esiste e now <
 * expires_at; GEO_ERR_NOT_FOUND se il token è sconosciuto, malformato o scaduto
 * (status uniforme, anti-enumerazione M3.2/O3.1: nessuna distinzione osservabile
 * fra i tre casi, UNAUTHENTICATED al filo); GEO_ERR_INVALID_ARG se sess, token o
 * out_user_id sono NULL.
 */
geo_status geo_session_validate(geo_session *sess, const char *token, time_t now,
                                geo_owner_id *out_user_id);

#endif /* GEO_SESSION_H */
