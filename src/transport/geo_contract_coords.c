#include "geo_contract_coords.h"

#include <stddef.h>

/*
 * Adapter schema -> dominio per il contratto Coordinates (E03, GREEN di E02).
 * Valida al confine ciò che il mirror C aggiunge al dominio: payload NULL e
 * messaggio assente (present == 0, message field proto3). La validazione
 * isfinite (NaN, ±Inf) è già il confine di costruzione di geo_point_create
 * (C02, A06): l'adapter la riusa e non la duplica. Coordinate finite, incluse
 * quelle oltre la fascia dichiarata |coordinata| <= 1e100 (A06), sono copiate
 * esattamente in out. Su errore lo stato di out non è specificato
 * (STANDARD-C.md §4.3).
 */
geo_status geo_contract_coords_to_point(const geo_contract_coords *coords,
                                        geo_point *out)
{
    if (coords == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (coords->present == 0) {
        return GEO_ERR_INVALID_ARG;
    }
    return geo_point_create(coords->x, coords->y, coords->z, out);
}
