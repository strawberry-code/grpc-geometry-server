#ifndef GEO_OWNER_GUARD_H
#define GEO_OWNER_GUARD_H

#include "geo_common.h"   /* geo_status (A07), geo_owner_id (A09) */
#include "geo_points.h"   /* geo_points, geo_point_id (C03/C04) */
#include "geo_figures.h"  /* geo_figures, geo_figure_id (C09/C10) */

/*
 * Guardia di ownership al confine gRPC (nodo F12, coppia GREEN di F11).
 *
 * Contratto UC-17 (A09, A10, A15): ogni RPC che targetizza una risorsa per id
 * (sposta punto, rimuovi punto, aggiungi faccia, colore di figura/faccia, area,
 * volume) deve verificare che la risorsa appartenga all'utente autenticato
 * PRIMA di invocare l'handler. È il secondo livello del modello di accesso a
 * due livelli (X4 di A15): l'autenticazione è al confine (interceptor F10,
 * geo_auth_check_context), l'ownership è qui, nel servizio. Il client presenta
 * solo il token, non decide nulla; la porta repository espone l'owner ma non
 * decide autorizzazione (A09).
 *
 * L'adapter gRPC generato (B07/E14) estrae l'id canonico (geo_owner_id) dal
 * contesto della chiamata (iniettato da F10) e, per ogni RPC per-id, chiama
 * geo_owner_guard_point o geo_owner_guard_figure PRIMA dell'handler. Su rifiuto
 * l'handler NON viene invocato: nessuna operazione eseguita e nessun side
 * effect (fail-secure, invariante X3 di A15). L'ordine è quello
 * anti-enumerazione di A09/M4.3: autenticazione, poi risoluzione e ownership,
 * poi validazione di dominio, poi mutazione o calcolo. Un id altrui con input
 * invalido risponde quindi come un id inesistente, non come un input invalido.
 *
 * Anti-enumerazione (M2.1/M4.1 di A15): la guardia collassa su
 * GEO_ERR_NOT_FOUND sia l'id inesistente sia la risorsa altrui, così
 * l'isolamento non conferma l'esistenza di risorse altrui. La distinzione
 * semantica (GEO_ERR_FOREIGN_OWNER) resta nel dominio per log e test di dominio
 * (C05), ma qui al confine il codice è NOT_FOUND, identico al caso di id
 * inesistente. Il messaggio al client è mappato da E11/E12, che producono lo
 * stesso messaggio per lo stesso status gRPC.
 *
 * La guardia non produce mai UNAUTHENTICATED: è lo status dell'interceptor F10,
 * fuori dal catalogo geo_status (A07), quindi fuori da questo modulo.
 *
 * I puntatori NULL (points/figures) sono errori di programmazione:
 * GEO_ERR_INVALID_ARG (STANDARD-C.md §4), coerente col resto del dominio.
 */

/*
 * Verifica che il punto id appartenga a owner (UC-17, RPC Points per-id:
 * MovePoint, DeletePoint).
 *
 * Parametri:
 *  - points: registro punti del servizio (C04). Non deve essere NULL.
 *  - id: id opaco del punto target.
 *  - owner: id canonico dell'utente dal contesto della chiamata (F10).
 *
 * Esiti:
 *  - points NULL: GEO_ERR_INVALID_ARG (errore di programmazione).
 *  - punto non nel registro: GEO_ERR_NOT_FOUND (P1.1 di A15).
 *  - punto di un altro utente: GEO_ERR_NOT_FOUND (M4.1 di A15, uniforme).
 *  - punto di owner: GEO_OK.
 */
geo_status geo_owner_guard_point(geo_points *points, geo_point_id id,
                                 geo_owner_id owner);

/*
 * Verifica che la figura id appartenga a owner (UC-17, RPC Figures/Geometry
 * per-id: AddFace, SetFigureColor, SetFaceColor, ComputeArea, ComputeVolume).
 *
 * Parametri:
 *  - figures: registro figure del servizio (C10). Non deve essere NULL.
 *  - id: id opaco della figura target.
 *  - owner: id canonico dell'utente dal contesto della chiamata (F10).
 *
 * Esiti:
 *  - figures NULL: GEO_ERR_INVALID_ARG (errore di programmazione).
 *  - figura non nel registro: GEO_ERR_NOT_FOUND (P1.1 di A15). Il dominio
 *    geo_figures_get risponde GEO_ERR_INVALID_ARG per l'id mancante (quirk
 *    storico del ramo C): la guardia normalizza su NOT_FOUND per l'uniformità
 *    anti-enumerazione con geo_owner_guard_point.
 *  - figura di un altro utente: GEO_ERR_NOT_FOUND (M4.1 di A15, uniforme).
 *  - figura di owner: GEO_OK.
 */
geo_status geo_owner_guard_figure(geo_figures *figures, geo_figure_id id,
                                  geo_owner_id owner);

#endif /* GEO_OWNER_GUARD_H */
