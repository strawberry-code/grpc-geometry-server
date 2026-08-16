/*
 * Stub minimo dell'adapter contratto -> dominio (nodo E04, coppia RED di E05).
 *
 * Restituiva sempre GEO_ERR_INVALID_ARG: la suite contract_figures falliva per
 * asserzione sui test di accettazione e mapping nel dominio (figura valida
 * creata, facce ordinate e persistite, colori applicati), mentre i test di
 * rifiuto passavano già. E05 ha implementato la funzione vera in
 * src/transport/geo_contract_figures.c (validazione schema al confine +
 * materializzazione in geo_figures) e questo stub è uscito dal build, restando
 * su disco come scaffolding di test (pattern D02/D03).
 *
 * Nota: l'header definitivo del contratto è src/transport/geo_contract_figures.h;
 * lo stub non è più compilato dal build, quindi l'include qui sotto richiederebbe
 * l'include path di src/transport se lo si volesse ricompilare a mano.
 */

#include "geo_contract_figures.h"

geo_status geo_contract_figure_apply(const geo_contract_figure *fig,
                                     geo_figures *svc,
                                     geo_points *points,
                                     geo_owner_id owner,
                                     geo_figure_record *out)
{
    (void)fig;
    (void)svc;
    (void)points;
    (void)owner;
    (void)out;
    return GEO_ERR_INVALID_ARG;
}
