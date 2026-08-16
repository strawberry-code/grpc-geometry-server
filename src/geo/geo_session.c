/*
 * Store sessioni/token del layer auth (nodo F08, coppia GREEN di F07).
 *
 * Implementazione in place dello stub di F07 (pattern geo_auth.c di F04): lo
 * store in memoria di A10. Contratto (geo_session.h):
 *  - token opachi da 32 byte casuali (arc4random_buf) codificati in hex minuscolo
 *    (64 caratteri), mappati a {user_id, expires_at} con TTL fisso di 24 ore;
 *  - issue emette un token fresco (due emissioni successive producono token
 *    diversi, randomicità fresca A10), registra l'entry {user_id, expires_at =
 *    now + TTL} e copia il token in token_out;
 *  - validate risolve il token nello store e rifiuta con GEO_ERR_NOT_FOUND
 *    uniforme per sconosciuto, malformato e scaduto (now >= expires_at, A10
 *    M3.2/O3.1): nessuna distinzione osservabile fra i tre casi, UNAUTHENTICATED
 *    al filo;
 *  - input NULL (sess, token, out, buffer di uscita) -> GEO_ERR_INVALID_ARG
 *    (errore di programmazione, STANDARD-C.md §4).
 *
 * Scelte deliberate:
 *  - cap fisso GEO_SESSION_MAX (come geo_points/geo_figures: il dominio MVP non
 *    alloca, STANDARD-C.md §4.3). Superato il cap con tutte le voci vive (non
 *    scadute) issue fallisce con GEO_ERR_CAPACITY; uno slot scaduto si riusa
 *    prima di dichiarare piena la tabella, così lo store non si satura finché i
 *    token muoiono per scadenza (A10: nessuna revoca nel MVP, il riavvio invalida
 *    tutto).
 *  - l'handle è allocato in geo_session_create (calloc) e rilasciato in destroy;
 *    il dominio MVP è a thread singolo (STANDARD-C.md §1), nessun lock.
 *  - il lookup di validate è una scansione lineare per uguaglianza del token hex
 *    esatto: un token malformato non può stare nella mappa (i token emessi sono
 *    sempre 64 hex), quindi ricade naturalmente in NOT_FOUND. La parità di tempo
 *    che conta per l'anti-enumerazione (A10 M2.4) è al login, non qui: il token
 *    è random a 256 bit, non enumerabile per tentativi (M3.2).
 */

#include "geo_session.h"

#include <stdlib.h>   /* arc4random_buf, calloc, free */
#include <string.h>   /* memcpy, strcmp */

/* Cap MVP dello store sessioni. A10 non lo definisce (come per gli utenti in
 * geo_store_fake.c, che introduce un cap locale): cap MVP allineato all'ordine
 * dei cap del dominio (GEO_POINTS_MAX 1024). */
#define GEO_SESSION_MAX 1024

/* Una voce dello store: il token hex (chiave di lookup) e l'entry
 * {user_id, expires_at} (A10). Lo slot libero ha token[0] == '\0' (un token
 * emesso non è mai vuoto). */
typedef struct geo_session_entry {
    char token[GEO_SESSION_TOKEN_BUF_LEN];
    geo_owner_id user_id;
    time_t expires_at;
} geo_session_entry;

struct geo_session {
    geo_session_entry entries[GEO_SESSION_MAX];
};

/* Cifra esadecimale minuscola di una semibase (0-15). */
static char hex_digit(unsigned v)
{
    static const char digits[] = "0123456789abcdef";
    return digits[v & 0x0fu];
}

/* Cerca una voce per token hex esatto. NULL se assente (token sconosciuto o
 * malformato: un token emesso è sempre 64 hex, quindi un token malformato non
 * può corrispondere a nessuna voce). */
static geo_session_entry *find_entry(geo_session *sess, const char *token)
{
    size_t i;

    for (i = 0; i < GEO_SESSION_MAX; ++i) {
        if (sess->entries[i].token[0] != '\0' &&
            strcmp(sess->entries[i].token, token) == 0) {
            return &sess->entries[i];
        }
    }
    return NULL;
}

geo_session *geo_session_create(void)
{
    return (geo_session *)calloc(1, sizeof(struct geo_session));
}

void geo_session_destroy(geo_session *sess)
{
    free(sess);
}

geo_status geo_session_issue(geo_session *sess, geo_owner_id user_id, time_t now,
                             char *token_out, size_t token_cap)
{
    unsigned char raw[GEO_SESSION_TOKEN_HEX_LEN / 2]; /* 32 byte casuali (A10) */
    geo_session_entry *slot;
    size_t i;

    if (sess == NULL || token_out == NULL ||
        token_cap < GEO_SESSION_TOKEN_BUF_LEN) {
        return GEO_ERR_INVALID_ARG;
    }

    /* Sceglie lo slot: il primo libero, altrimenti il primo già scaduto (uno
     * scaduto non è più valido per validate: riusarlo non perde nessuna sessione
     * viva). Se tutte le voci sono vive e la tabella è piena -> GEO_ERR_CAPACITY. */
    slot = NULL;
    for (i = 0; i < GEO_SESSION_MAX; ++i) {
        if (sess->entries[i].token[0] == '\0') {
            slot = &sess->entries[i];
            break;
        }
        if (sess->entries[i].expires_at <= now) {
            slot = &sess->entries[i];
            break;
        }
    }
    if (slot == NULL) {
        return GEO_ERR_CAPACITY;
    }

    /* Token opaco: 32 byte casuali, hex minuscolo 64 caratteri (A10). */
    arc4random_buf(raw, sizeof raw);
    for (i = 0; i < sizeof raw; ++i) {
        slot->token[i * 2] = hex_digit((unsigned)(raw[i] >> 4));
        slot->token[i * 2 + 1] = hex_digit((unsigned)(raw[i] & 0x0fu));
    }
    slot->token[GEO_SESSION_TOKEN_HEX_LEN] = '\0';
    slot->user_id = user_id;
    slot->expires_at = now + (time_t)GEO_SESSION_TTL_SECONDS;

    memcpy(token_out, slot->token, sizeof slot->token);
    return GEO_OK;
}

geo_status geo_session_validate(geo_session *sess, const char *token, time_t now,
                                geo_owner_id *out_user_id)
{
    geo_session_entry *entry;

    if (sess == NULL || token == NULL || out_user_id == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    entry = find_entry(sess, token);
    if (entry == NULL) {
        /* Sconosciuto o malformato: status uniforme (A10 M3.2). */
        return GEO_ERR_NOT_FOUND;
    }
    if (now >= entry->expires_at) {
        /* Scaduto: lo STESSO status dello sconosciuto (A10 O3.1/M3.2), nessuna
         * distinzione osservabile. */
        return GEO_ERR_NOT_FOUND;
    }
    *out_user_id = entry->user_id;
    return GEO_OK;
}
