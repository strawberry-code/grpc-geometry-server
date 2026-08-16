/*
 * Mapping errore di dominio -> status gRPC + messaggio sicuro (E12, coppia GREEN
 * di E11). Implementa la tabella di A07 in place sullo stub RED: ogni geo_status
 * del catalogo (geo_common.h) restituisce lo status del mirror geo_grpc_status
 * indicato in tabella e il messaggio fisso corrispondente.
 *
 *  - GEO_ERR_FOREIGN_OWNER collassa su GEO_GRPC_NOT_FOUND con il messaggio
 *    identico a GEO_ERR_NOT_FOUND, byte per byte (A09, anti-enumerazione): il
 *    client non deve poter distinguere una risorsa altrui da una inesistente, e
 *    non espone mai il codice interno di ownership. La distinzione resta nei log
 *    server.
 *  - GEO_OK restituisce GEO_GRPC_OK con messaggio vuoto: nessuno status di errore
 *    da comunicare (A07).
 *  - out_msg NULL o out_msg_cap 0 sono errori di programmazione (STANDARD-C.md
 *    §4) -> GEO_GRPC_INVALID_ARGUMENT, rifiutati prima di qualunque mapping.
 *
 * I messaggi sono stringhe fisse, generiche e documentate, una per status, mai
 * dettagli interni e mai interpolate (A07, politica dei messaggi; A02 UC-19).
 * Il fallback safe (INVALID_ARGUMENT + "argomento non valido") copre un valore
 * non-enum che attraversasse il confine: l'esito non espone dettagli interni né
 * scrive memoria non inizializzata. Un enumeratore futuro del catalogo, invece,
 * ferma la build sotto -Wswitch/-Werror finché non riceve il suo case (Jidoka):
 * nessun errore di dominio nuovo può arrivare al client col messaggio sbagliato
 * in silenzio (verificato su clang 18.1.8, 2026-08-16).
 */

#include "geo_contract_status.h"

#include <stdio.h> /* snprintf */

geo_grpc_status geo_contract_status_to_grpc(geo_status st, char *out_msg, size_t out_msg_cap)
{
    /* Fallback sicuro per un valore non-enum. Ogni enumeratore del catalogo
     * (A07) ha il proprio case sotto: -Wswitch/-Werror impone di aggiornare la
     * tabella quando il catalogo si estende. Il valore iniziale di msg/gs è
     * letto solo nel path non-enum (la switch non ha default): clang-analyzer
     * lo marca dead store perché -Wswitch assume st sempre valido, falso
     * positivo. */
    geo_grpc_status gs = GEO_GRPC_INVALID_ARGUMENT;
    const char *msg = "argomento non valido"; // NOLINT(clang-analyzer-deadcode.DeadStores)

    if (out_msg == NULL || out_msg_cap == 0) {
        return GEO_GRPC_INVALID_ARGUMENT;
    }

    switch (st) {
        case GEO_OK:
            gs = GEO_GRPC_OK;
            msg = "";
            break;
        case GEO_ERR_INVALID_ARG:
            gs = GEO_GRPC_INVALID_ARGUMENT;
            msg = "argomento non valido";
            break;
        case GEO_ERR_NOT_FOUND:
        case GEO_ERR_FOREIGN_OWNER:
            /* Collasso anti-enumerazione (A09): la risorsa altrui risponde
             * esattamente come quella inesistente, stesso status e stesso
             * messaggio byte per byte, per non confermare l'esistenza. */
            gs = GEO_GRPC_NOT_FOUND;
            msg = "risorsa non trovata";
            break;
        case GEO_ERR_CAPACITY:
            gs = GEO_GRPC_RESOURCE_EXHAUSTED;
            msg = "risorse esaurite";
            break;
        case GEO_ERR_DEGENERATE:
            gs = GEO_GRPC_INVALID_ARGUMENT;
            msg = "figura degenere";
            break;
        case GEO_ERR_TOPOLOGY:
            gs = GEO_GRPC_FAILED_PRECONDITION;
            msg = "topologia non valida";
            break;
        case GEO_ERR_VOLUME_NOT_COMPUTABLE:
            gs = GEO_GRPC_FAILED_PRECONDITION;
            msg = "volume non calcolabile";
            break;
        case GEO_ERR_OVERFLOW:
            gs = GEO_GRPC_OUT_OF_RANGE;
            msg = "valore fuori dal range rappresentabile";
            break;
        case GEO_ERR_CONFLICT:
            gs = GEO_GRPC_ABORTED;
            msg = "conflitto di modifica";
            break;
    }

    (void)snprintf(out_msg, out_msg_cap, "%s", msg);
    return gs;
}
