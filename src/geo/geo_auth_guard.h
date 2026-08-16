#ifndef GEO_AUTH_GUARD_H
#define GEO_AUTH_GUARD_H

#include "geo_common.h"   /* geo_status (A07), geo_owner_id (A09) */
#include "geo_session.h"  /* geo_session: store sessioni/token (F08) */

#include <stddef.h>       /* size_t */
#include <time.h>         /* time_t: orologio del TTL (A10) */

/*
 * Guardia di autenticazione al confine gRPC (nodo F10, coppia GREEN di F09).
 *
 * Contratto UC-16 (A09, A10): ogni RPC protetta deve presentare nei metadata
 * gRPC l'intestazione `authorization: Bearer <token>` (A09). La guardia estrae
 * il bearer token dall'header, lo valida contro lo store sessioni (geo_session,
 * F08) e, su successo, risolve l'id canonico dell'utente (geo_owner_id, A09),
 * che l'interceptor F10 inietta nel contesto della chiamata. Il controllo non è
 * mai lato client: il client presenta solo il token, non decide nulla (A09).
 *
 * Registrazione e login sono gli UNICI metodi anonimi (E10, A10): l'interceptor
 * le riconosce dal nome del metodo gRPC e passa GEO_AUTH_SCOPE_ANON. Su scope
 * ANON la guardia è un pass-through: GEO_OK senza ispezionare l'header, così le
 * due RPC pubbliche restano raggiungibili senza token (UC-01/UC-02).
 *
 * Fail-secure (invariante X3 di A15): la guardia è chiamata PRIMA dell'handler
 * e ogni esito diverso da GEO_OK significa "rifiuta senza eseguire". Tutte le
 * modalità di rifiuto (token assente, header malformato, token sconosciuto,
 * token scaduto) producono lo STESSO status GEO_ERR_NOT_FOUND (M3.2/O3.1,
 * anti-enumerazione: nessuna distinzione osservabile), che l'interceptor mappa
 * su UNAUTHENTICATED al filo (E11/E12). La guardia non produce mai
 * UNAUTHENTICATED: è uno status di confine, fuori dal catalogo geo_status (A07),
 * quindi fuori da questo modulo.
 *
 * I puntatori NULL (sess, out_user_id) sono errori di programmazione:
 * GEO_ERR_INVALID_ARG, coerente col resto del dominio (STANDARD-C.md §4). Lo
 * stato di out_user_id su errore non è specificato (STANDARD-C.md §4.3).
 */

/* Ambito della RPC: Register/Login (E10) sono gli unici metodi anonimi. */
typedef enum geo_auth_scope {
    GEO_AUTH_SCOPE_ANON = 0,   /* RPC Auth.Register / Auth.Login: nessuna guardia */
    GEO_AUTH_SCOPE_PROTECTED   /* ogni altra RPC: la guardia si applica (UC-16) */
} geo_auth_scope;

/* Prefisso dello schema di autorizzazione (A09/A10): `authorization: Bearer
 * <token>`. Il confronto sull'header è case-insensitive per lo schema (RFC 7235:
 * i nomi di scheme sono case-insensitive), quindi "Bearer", "bearer" e "BEARER"
 * sono accettati. Il token resta opaco: 32 byte casuali in hex minuscolo (64
 * caratteri, A10). */
#define GEO_AUTH_BEARER_PREFIX "Bearer "

/*
 * Decide l'accesso per una RPC gRPC (UC-16): estrae il bearer dall'header
 * Authorization, lo valida contro lo store sessioni e risolve l'id canonico.
 *
 * Parametri:
 *  - sess: store sessioni/token (F08). Non deve essere NULL.
 *  - scope: GEO_AUTH_SCOPE_ANON per Register/Login (pass-through, GEO_OK senza
 *    ispezionare l'header); GEO_AUTH_SCOPE_PROTECTED per ogni altra RPC.
 *  - auth_header: valore dell'intestazione `authorization` dei metadata gRPC,
 *    oppure NULL se assente (token non presentato, M3.2).
 *  - now: orologio corrente (time(NULL) in produzione; i test passano valori
 *    controllati per la scadenza, pattern geo_session O3.1).
 *  - out_user_id: riceve l'id canonico dell'utente quando GEO_OK.
 *
 * Esiti:
 *  - scope == GEO_AUTH_SCOPE_ANON: GEO_OK (metodo anonimo, nessun token).
 *  - auth_header NULL o non in forma `<scheme> <token>` con scheme Bearer
 *    (case-insensitive): GEO_ERR_NOT_FOUND (malformato, M3.2).
 *  - token sconosciuto o scaduto: GEO_ERR_NOT_FOUND (delega a geo_session_validate).
 *  - sess o out_user_id NULL: GEO_ERR_INVALID_ARG (errore di programmazione).
 *
 * GEO_OK implica *out_user_id = id risolto; ogni altro esito non scrive
 * out_user_id (non specificato) e l'interceptor NON deve invocare l'handler.
 */
geo_status geo_auth_check_context(geo_session *sess, geo_auth_scope scope,
                                  const char *auth_header, time_t now,
                                  geo_owner_id *out_user_id);

#endif /* GEO_AUTH_GUARD_H */
