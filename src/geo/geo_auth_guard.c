/*
 * Guardia di autenticazione al confine gRPC (nodo F10, coppia GREEN di F09).
 *
 * Implementazione in place dello stub di F09 (pattern geo_session.c): estrae
 * il bearer token dall'header Authorization, lo valida contro lo store sessioni
 * (geo_session, F08) e, su successo, risolve l'id canonico (geo_owner_id, A09).
 * Contratto (geo_auth_guard.h, A09/A10):
 *  - scope GEO_AUTH_SCOPE_ANON: pass-through GEO_OK senza ispezionare l'header:
 *    Register/Login (E10) sono gli unici metodi pubblici e restano raggiungibili
 *    senza token. Il pass-through non scrive *out_user_id (nessun id risolto).
 *  - auth_header NULL o non in forma `<scheme> <token>` con scheme Bearer
 *    (case-insensitive, RFC 7235): GEO_ERR_NOT_FOUND (malformato, M3.2);
 *  - token sconosciuto, malformato o scaduto: GEO_ERR_NOT_FOUND uniforme, per
 *    delega a geo_session_validate (A10 M3.2/O3.1): nessuna distinzione
 *    osservabile fra le modalita', UNAUTHENTICATED al filo (E11/E12);
 *  - input NULL (sess, out_user_id): GEO_ERR_INVALID_ARG (errore di
 *    programmazione, STANDARD-C.md §4), verificato prima dello scope: il NULL
 *    resta un errore anche su scope ANON (il contratto non fa eccezioni).
 *
 * Scelte deliberate:
 *  - il confronto dello scheme e' case-insensitive ma puramente ASCII (RFC 7235:
 *    i nomi di scheme sono case-insensitive): piega manuale del caso senza
 *    locale, nessuna dipendenza POSIX (niente strncasecmp), portabile su C11
 *    strict. Lo scheme "Bearer" e' ASCII puro, quindi la piega non ha ambiguita'.
 *  - la guardia strlen() prima del confronto del prefisso evita un overread su
 *    header piu' corti del prefisso (es. "B", "Bearer" senza spazio): il ciclo
 *    non legge mai oltre i primi GEO_AUTH_BEARER_PREFIX_LEN caratteri validi.
 *  - il rifiuto uniforme collassa in GEO_ERR_NOT_FOUND anche per assente e
 *    malformato (A09/A10 M3.2, anti-enumerazione): la guardia non produce mai
 *    UNAUTHENTICATED, che e' uno status di confine fuori dal catalogo geo_status.
 */

#include "geo_auth_guard.h"

#include <string.h>   /* strlen */

/* Lunghezza del prefisso "Bearer " senza il NUL (sizeof - 1). */
#define GEO_AUTH_BEARER_PREFIX_LEN (sizeof(GEO_AUTH_BEARER_PREFIX) - 1)

/* Confronto ASCII case-insensitive di due caratteri (RFC 7235). Ritorna 1 se a
 * e b sono la stessa lettera, o lo stesso carattere non alfabetico. */
static int char_ieq(unsigned char a, unsigned char b)
{
    if (a >= 'A' && a <= 'Z') {
        a = (unsigned char)(a + ('a' - 'A'));
    }
    if (b >= 'A' && b <= 'Z') {
        b = (unsigned char)(b + ('a' - 'A'));
    }
    return a == b;
}

/* Verifica che l'header inizi con GEO_AUTH_BEARER_PREFIX, case-insensitive.
 * Precondizione: strlen(auth_header) >= GEO_AUTH_BEARER_PREFIX_LEN, verificata
 * dal chiamante, cosi' il confronto non legge mai oltre i primi
 * GEO_AUTH_BEARER_PREFIX_LEN caratteri (niente overread su header corti). */
static int has_bearer_prefix(const char *auth_header)
{
    size_t i;

    for (i = 0; i < GEO_AUTH_BEARER_PREFIX_LEN; ++i) {
        if (!char_ieq((unsigned char)auth_header[i],
                      (unsigned char)GEO_AUTH_BEARER_PREFIX[i])) {
            return 0;
        }
    }
    return 1;
}

geo_status geo_auth_check_context(geo_session *sess, geo_auth_scope scope,
                                  const char *auth_header, time_t now,
                                  geo_owner_id *out_user_id)
{
    const char *token;

    if (sess == NULL || out_user_id == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    if (scope == GEO_AUTH_SCOPE_ANON) {
        /* Register/Login (E10): metodo pubblico, pass-through senza token.
         * *out_user_id non e' scritto: nessun id canonico da risolvere. */
        return GEO_OK;
    }

    if (auth_header == NULL ||
        strlen(auth_header) < GEO_AUTH_BEARER_PREFIX_LEN ||
        !has_bearer_prefix(auth_header)) {
        /* Assente o malformato (M3.2): rifiuto uniforme, nessuna esecuzione. */
        return GEO_ERR_NOT_FOUND;
    }

    token = auth_header + GEO_AUTH_BEARER_PREFIX_LEN;
    /* Delega a F08: risolve l'id canonico (GEO_OK) oppure rifiuta uniforme
     * (GEO_ERR_NOT_FOUND) per sconosciuto, malformato o scaduto (O3.1). */
    return geo_session_validate(sess, token, now, out_user_id);
}
