#ifndef GEO_COMMON_H
#define GEO_COMMON_H

#include <stdint.h>

/*
 * Tipi di dominio condivisi fra i moduli del servizio (estrazione di C09).
 *
 * geo_owner_id: id opaco dell'utente proprietario (A09). È il principal
 * canonico su cui si chiava l'ownership di ogni risorsa (punto, figura):
 * assegnato alla registrazione, stabile nel tempo, mai interpretato dal
 * dominio. Al confine gRPC deriva dal bearer token (F10).
 *
 * Header-only: non ha un .c associato (solo tipi, nessuna funzione). Definirlo
 * qui evita che geo_figures.h dipenda da geo_points.h per il solo owner:
 * l'estrazione era rimandata da C03 a C09, quando il secondo consumatore è
 * diventato reale.
 */

/*
 * Catalogo errori di dominio (A07). L'enum vive qui, il tipo condiviso da
 * punti, figure e porta repository; è stato spostato da geo_point.h in D01
 * (movimento meccanico prescritto da A07, valori invariati: GEO_OK resta 0 e
 * GEO_ERR_INVALID_ARG mantiene il valore, i test esistenti compilano).
 *
 * La tabella di mapping verso gli status gRPC è di E12; qui c'è il contratto
 * di dominio puro. GEO_ERR_FOREIGN_OWNER resta semanticamente distinto per
 * log e test di dominio, ma il confine lo collassa su NOT_FOUND (A09,
 * anti-enumerazione). UNAUTHENTICATED non è nel catalogo: è uno status di
 * confine prodotto dall'interceptor F10, non un errore del dominio C (A07).
 * GEO_ERR_NOMEM non esiste: il dominio MVP non alloca, i registri hanno cap
 * fisso; eventuali fallimenti di memoria/I/O del ramo D mappano sui codici
 * esistenti o aggiungono codici nuovi (A07, decisione rinviata al ramo D).
 */
typedef enum geo_status {
    GEO_OK = 0,                  /* successo */
    GEO_ERR_INVALID_ARG,         /* input invalido: NULL, coordinate non finite, label fuori range */
    GEO_ERR_NOT_FOUND,           /* risorsa inesistente: id non presente nel registro */
    GEO_ERR_FOREIGN_OWNER,       /* risorsa di un altro utente (A09); mai esposto al client */
    GEO_ERR_CAPACITY,            /* registro pieno: oltre GEO_POINTS_MAX / GEO_FIGURES_MAX */
    GEO_ERR_DEGENERATE,          /* figura o faccia degenere (predicati A06) */
    GEO_ERR_TOPOLOGY,            /* topologia non valida: bordo aperto, orientamento incoerente */
    GEO_ERR_VOLUME_NOT_COMPUTABLE, /* volume non calcolabile: figura piana aperta (A05) */
    GEO_ERR_OVERFLOW,            /* risultato non finito al confine di area/volume (A06) */
    GEO_ERR_CONFLICT,            /* conflitto di modifica: aggiornamento obsoleto (UC-18, D12/D13) */
} geo_status;

typedef struct geo_owner_id {
    uint64_t value;
} geo_owner_id;

/*
 * Colore RGB (A08): un canale per byte 0-255, lo spazio colore nativo dei
 * display. Nel dominio il range è garantito per costruzione (uint8_t): la
 * validazione [0,255] dei canali protobuf uint32 vive al confine dell'adapter
 * (E07), non qui. Non esiste formato testuale nel dominio. Il colore è un
 * attributo di presentazione: non entra nei calcoli geometrici (area/volume) né
 * nella validazione topologica. Consumato da figura e faccia (C19/C20).
 */
typedef struct geo_color {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} geo_color;

/*
 * Precisione geometrica del dominio (A06). Epsilon adimensionale relativo,
 * applicato ai predicati di degenerazione contro un riferimento di scala
 * per-elemento: triangolo degenere quando |u x v| <= GEO_EPS * |u| * |v|
 * (collinearità dal vertice di ventaglio), solido degenere quando
 * |V| <= GEO_EPS * sum|contrib|. Magnitudine motivata in A06: il rumore dei
 * predicati è ~2e-16 relativo, quindi 1e-12 sta ~4 ordini sopra il rumore e
 * ~6 sotto un triangolo visibilmente valido. Consumato da C12 (faccia
 * orientata) e da C13/C14 (area/volume).
 */
#define GEO_EPS 1e-12

#endif /* GEO_COMMON_H */
