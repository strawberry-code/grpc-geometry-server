/*
 * Guardia di ownership al confine gRPC (nodo F12, coppia GREEN di F11).
 *
 * Implementazione in place dello stub di F11 (pattern geo_auth_guard.c di F10):
 * risolve la risorsa target per id (geo_points_get / geo_figures_get) e
 * confronta record.owner con l'id canonico dell'utente autenticato (geo_owner_id
 * di A09, iniettato nel contesto della chiamata da F10). Contratto
 * (geo_owner_guard.h, A09/A15):
 *  - puntatori NULL (points/figures): GEO_ERR_INVALID_ARG (errore di
 *    programmazione, STANDARD-C.md §4), verificato prima di toccare i registri;
 *  - risorsa non nel registro: GEO_ERR_NOT_FOUND (P1.1 di A15). Per la figura la
 *    get risponde GEO_ERR_INVALID_ARG per l'id mancante (quirk storico del ramo
 *    C): la guardia normalizza su NOT_FOUND per l'uniformità con il punto;
 *  - risorsa di un altro utente: GEO_ERR_NOT_FOUND uniforme, identico all'id
 *    inesistente (anti-enumerazione A09/M2.1/M4.1): l'isolamento non conferma
 *    l'esistenza di risorse altrui;
 *  - risorsa di owner: GEO_OK.
 *
 * Scelte deliberate:
 *  - la distinzione semantica GEO_ERR_FOREIGN_OWNER resta nel dominio per log e
 *    test di dominio (C05); qui al confine il codice è NOT_FOUND, identico al
 *    caso di id inesistente (A09). Il messaggio al client è mappato da E11/E12,
 *    che producono lo stesso messaggio per lo stesso status gRPC.
 *  - la guardia non produce mai UNAUTHENTICATED: è lo status dell'interceptor
 *    F10, fuori dal catalogo geo_status (A07), quindi fuori da questo modulo.
 *  - l'ordine dei controlli è quello anti-enumerazione di A09/M4.3:
 *    autenticazione (F10), poi risoluzione e ownership qui, poi validazione di
 *    dominio nell'handler. La guardia si ferma alla ownership: un id altrui con
 *    input invalido risponde come un id inesistente, non come un input invalido,
 *    e l'handler NON viene invocato (nessun side effect, invariante X3 di A15).
 */

#include "geo_owner_guard.h"

geo_status geo_owner_guard_point(geo_points *points, geo_point_id id,
                                 geo_owner_id owner)
{
    geo_point_record record;
    geo_status st;

    if (points == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    st = geo_points_get(points, id, &record);
    if (st != GEO_OK) {
        return st; /* id non registrato: GEO_ERR_NOT_FOUND (P1.1 di A15) */
    }
    if (record.owner.value != owner.value) {
        /* Risorsa altrui: rifiuto uniforme, identico all'id inesistente
         * (anti-enumerazione M4.1 di A15). Mai FOREIGN_OWNER al confine. */
        return GEO_ERR_NOT_FOUND;
    }
    return GEO_OK;
}

geo_status geo_owner_guard_figure(geo_figures *figures, geo_figure_id id,
                                  geo_owner_id owner)
{
    geo_figure_record record;
    geo_status st;

    if (figures == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    st = geo_figures_get(figures, id, &record);
    if (st == GEO_ERR_INVALID_ARG) {
        /* Quirk del ramo C: geo_figures_get risponde INVALID_ARG per l'id non
         * registrato. Normalizza su NOT_FOUND per l'uniformità
         * anti-enumerazione con geo_owner_guard_point (P1.1 di A15). */
        return GEO_ERR_NOT_FOUND;
    }
    if (st != GEO_OK) {
        return st;
    }
    if (record.owner.value != owner.value) {
        /* Risorsa altrui: rifiuto uniforme (M4.1 di A15). */
        return GEO_ERR_NOT_FOUND;
    }
    return GEO_OK;
}
