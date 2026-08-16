#ifndef GEO_CONTRACT_COORDS_H
#define GEO_CONTRACT_COORDS_H

#include "geo_common.h" /* geo_status: catalogo errori di dominio (A07) */
#include "geo_point.h"  /* geo_point: il dominio di destinazione (C02) */

/*
 * Mirror C del messaggio proto Coordinates (proto/geometry/v1/points.proto,
 * package geometry.v1). È la forma in cui il contratto coordinate è testabile
 * senza protoc (non ancora installato: installazione a B11, generazione a E14):
 * i campi double del messaggio diventano i campi x/y/z e la presenza del
 * messaggio sul filo (message field, proto3) diventa il flag present.
 *
 * Semantica del "mancante" (deciso in E02):
 *  - in proto3 i campi double non hanno presenza: un asse omesso vale 0.0,
 *    quindi "asse mancante" NON è distinguibile da zero esplicito e collassa su
 *    una coordinata valida (A06). Lo zero è accettato, non è un errore di schema.
 *  - i message field hanno presenza: una CreatePointRequest senza il campo coords
 *    è un caso distinguibile e va rifiutata al confine (INVALID_ARGUMENT, A07).
 *    È il caso che present == 0 codifica qui.
 *
 * Header definitivo dell'adapter (E03), migrato da test/unit/geo_contract_coords.h
 * dove era scaffolding di test (la collocazione in src/ era decisione di E03):
 * qui vive l'adapter schema -> dominio che la suite contract_coords consuma. Lo
 * stub test/unit/stub_contract_coords.c resta su disco come scaffolding di test,
 * fuori dal build (pattern D02/D03).
 */
typedef struct geo_contract_coords {
    int present; /* 1 = messaggio Coordinates presente sul filo, 0 = assente */
    double x;
    double y;
    double z;
} geo_contract_coords;

/*
 * Adapter contratto -> dominio (E03). Verifica il contratto coordinate al
 * confine e produce il geo_point di destinazione:
 *  - coords o out NULL -> GEO_ERR_INVALID_ARG;
 *  - present == 0 (coordinate mancanti sul filo) -> GEO_ERR_INVALID_ARG;
 *  - coordinata non finita (NaN, ±Inf) su un qualunque asse -> GEO_ERR_INVALID_ARG
 *    (A06, C01);
 *  - coordinate finite, incluse quelle oltre la fascia dichiarata
 *    |coordinata| <= 1e100 (A06: la fascia è il dominio del calcolo, non un
 *    check di costruzione) -> GEO_OK e copia esatta delle coordinate in out.
 * La validazione isfinite vive già in geo_point_create (C02): l'adapter la
 * riusa e traduce l'esito nel contratto, senza duplicare il controllo. Su
 * errore lo stato di out non è specificato (STANDARD-C.md §4.3).
 */
geo_status geo_contract_coords_to_point(const geo_contract_coords *coords,
                                        geo_point *out);

#endif /* GEO_CONTRACT_COORDS_H */
