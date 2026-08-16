/*
 * Stub minimo dell'adapter contratto -> dominio per i colori (nodo E06, coppia
 * RED di E07).
 *
 * Compila e linka le firme di geo_contract_set_figure_color e
 * geo_contract_set_face_color restituendo sempre GEO_ERR_INVALID_ARG: la suite
 * contract_colors fallisce per asserzione sui test di accettazione (colori
 * validi applicati e mappati in geo_color, presente-nero distinto da assente,
 * precedenza eff(fig,f) di A08 sui dati persistiti), mentre i test di rifiuto
 * (canale fuori range, payload NULL) passano già, perché lo stub non ha un
 * percorso di successo. E07 implementa gli adapter veri (validazione [0,255]
 * al confine + delega a geo_figures_set_color/set_face_color) e questo stub
 * esce dal build, restando su disco come scaffolding di test (pattern
 * D02/D03, come contract_coords/stub_contract_coords.c).
 *
 * È scaffolding di test, non l'adapter: nessuna logica, solo i simboli per
 * far linkare la suite finché E07 non consegna l'implementazione.
 */

#include "geo_contract_colors.h"

geo_status geo_contract_set_figure_color(const geo_contract_color *color,
                                         geo_figures *svc,
                                         geo_figure_id figure)
{
    (void)color;
    (void)svc;
    (void)figure;
    return GEO_ERR_INVALID_ARG;
}

geo_status geo_contract_set_face_color(const geo_contract_color *color,
                                       geo_figures *svc,
                                       geo_figure_id figure,
                                       uint32_t face_index)
{
    (void)color;
    (void)svc;
    (void)figure;
    (void)face_index;
    return GEO_ERR_INVALID_ARG;
}
