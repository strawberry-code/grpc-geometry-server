#include "geo_point.h"

#include <math.h>
#include <stddef.h>

void geo_point_zero(geo_point *out)
{
    out->x = 0.0;
    out->y = 0.0;
    out->z = 0.0;
}

/*
 * Validazione al confine di costruzione (C01/C02, A06): rifiuta out NULL e
 * coordinate non finite (NaN, ±Inf) con il codice generico GEO_ERR_INVALID_ARG.
 * La nomenclatura completa degli errori di dominio la definisce A07; qui basta
 * il codice generico di STANDARD-C.md §4.3, senza inventarne di specifici.
 *
 * La fascia dichiarata |coordinata| <= 1e100 è il dominio del calcolo, non un
 * check di costruzione: un valore finito oltre la fascia resta accettato e
 * l'eventuale overflow intermedio si rende visibile al confine di area/volume
 * (C15-C18). Su errore lo stato di out non è specificato (STANDARD-C.md §4.3).
 */
geo_status geo_point_create(double x, double y, double z, geo_point *out)
{
    if (out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (!isfinite(x) || !isfinite(y) || !isfinite(z)) {
        return GEO_ERR_INVALID_ARG;
    }
    out->x = x;
    out->y = y;
    out->z = z;
    return GEO_OK;
}
