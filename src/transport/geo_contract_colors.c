#include "geo_contract_colors.h"

#include <stddef.h>

/*
 * Adapter schema -> dominio per i colori (E07, GREEN di E06).
 *
 * Ripartizione dei controlli (coerente con A08 e C20):
 *  - qui, al confine, i rifiuti di puro schema che il mirror C aggiunge al
 *    dominio: color NULL o svc NULL, e canali fuori [0,255] (A08: i uint32 del
 *    protobuf si validano qui, il dominio è uint8_t e non la conosce). Avvengono
 *    prima della delega: un colore rifiutato non muta il registro;
 *  - figura inesistente e faccia inesistente sono delegate a
 *    geo_figures_set_color (C20, UC-14) e geo_figures_set_face_color (C20,
 *    UC-15), che restituiscono GEO_ERR_NOT_FOUND (A07/A08): non si duplica la
 *    ricerca nel registro.
 *
 * Su colori validi si traduce il geo_contract_color (uint32) nel geo_color del
 * dominio (uint8_t) e si delega: il colore di figura come default per le facce
 * (UC-14), l'override di faccia sull'indice nell'array (UC-15). La precedenza
 * eff(fig,f) di A08 non è qui: è la semantica del record dopo l'applicazione
 * dei due colori, che la suite E06 verifica sui dati persistiti.
 */

/* Predicato di validazione del range dei canali (A08): un colore del contratto
 * è valido se ogni canale uint32 sta in [0,255]. */
static int color_in_range(const geo_contract_color *color)
{
    return color->r <= 255u && color->g <= 255u && color->b <= 255u;
}

geo_status geo_contract_set_figure_color(const geo_contract_color *color,
                                         geo_figures *svc,
                                         geo_figure_id figure)
{
    geo_color c;

    if (color == NULL || svc == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (!color_in_range(color)) {
        return GEO_ERR_INVALID_ARG;
    }

    c.r = (uint8_t)color->r;
    c.g = (uint8_t)color->g;
    c.b = (uint8_t)color->b;
    return geo_figures_set_color(svc, figure, c);
}

geo_status geo_contract_set_face_color(const geo_contract_color *color,
                                       geo_figures *svc,
                                       geo_figure_id figure,
                                       uint32_t face_index)
{
    geo_color c;

    if (color == NULL || svc == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (!color_in_range(color)) {
        return GEO_ERR_INVALID_ARG;
    }

    c.r = (uint8_t)color->r;
    c.g = (uint8_t)color->g;
    c.b = (uint8_t)color->b;
    return geo_figures_set_face_color(svc, figure, face_index, c);
}
