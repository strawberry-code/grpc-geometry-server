#ifndef GEO_POINT_H
#define GEO_POINT_H

#include "geo_common.h" /* geo_status: l'enum di dominio (A07) vive in geo_common.h */

/*
 * Punto 3D con coordinate double (value object del dominio geometrico).
 *
 * Contratto di costruzione (nodo C01, decisione A06): geo_point_create accetta
 * coordinate finite e le copia nel punto; rifiuta coordinate non finite (NaN,
 * ±Inf) al confine di costruzione con un geo_status non GEO_OK (controllo
 * isfinite, A06). Fascia dichiarata |coordinata| <= 1e100: è il dominio del
 * calcolo, non un check aggiuntivo di costruzione (l'overflow intermedio si
 * rende visibile al confine di area/volume, C15-C18). La nomenclatura completa
 * degli errori di dominio la completa A07; qui c'è il minimo per costruire il
 * punto.
 *
 * Il modulo è nato come dimostrazione del nodo B03 (set strict C11 di
 * STANDARD-C.md §2, disciplina header/sorgente §4.2) e ora ospita la prima
 * coppia TDD del ramo C: C01 (test coordinate finite) -> C02 (implementazione
 * del value object).
 */

typedef struct geo_point {
    double x;
    double y;
    double z;
} geo_point;

/* Azzera un punto in place. Pattern out-param di STANDARD-C.md §4.3. */
void geo_point_zero(geo_point *out);

/*
 * Costruisce un punto da coordinate double. Accetta solo coordinate finite:
 * NaN e ±Inf sono rifiutati al confine con un geo_status non GEO_OK (A06). out
 * non deve essere NULL (GEO_ERR_INVALID_ARG). Su successo copia le coordinate
 * in out e restituisce GEO_OK. Lo stato di out su errore non è specificato.
 * Pattern out-param di STANDARD-C.md §4.3.
 */
geo_status geo_point_create(double x, double y, double z, geo_point *out);

#endif /* GEO_POINT_H */
