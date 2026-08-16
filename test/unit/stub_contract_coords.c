/*
 * Stub minimo dell'adapter contratto -> dominio (nodo E02, coppia RED di E03).
 *
 * Restituiva sempre GEO_ERR_INVALID_ARG: la suite contract_coords falliva per
 * asserzione sui test di accettazione (coordinate finite, banda 1e100, mapping
 * nel geo_point), mentre i test di rifiuto (NaN/±Inf, coordinate mancanti,
 * payload NULL) passavano già. E03 ha implementato la funzione vera in
 * src/transport/geo_contract_coords.c (validazione delegata a geo_point_create,
 * rifiuto del messaggio assente, copia nel geo_point) e questo stub è uscito dal
 * build, restando su disco come scaffolding di test (pattern D02/D03).
 *
 * Nota: l'header definitivo del contratto è src/transport/geo_contract_coords.h;
 * lo stub non è più compilato dal build, quindi l'include qui sotto richiederebbe
 * l'include path di src/transport se lo si volesse ricompilare a mano.
 */

#include "geo_contract_coords.h"

geo_status geo_contract_coords_to_point(const geo_contract_coords *coords,
                                        geo_point *out)
{
    (void)coords;
    (void)out;
    return GEO_ERR_INVALID_ARG;
}
