#include "geo_contract_figures.h"

#include <stddef.h>
#include <stdint.h>

/*
 * Adapter schema -> dominio per il contratto Figure (E05, GREEN di E04).
 *
 * Ripartizione dei controlli (deciso in E04, coerente con A08 e C12):
 *  - qui, al confine, i rifiuti di puro schema che il mirror C aggiunge al
 *    dominio: payload NULL, has_id == 0 (A04), cap delle facce e dei vertici
 *    (A03) e canali dei colori fuori [0,255] (A08: i uint32 del protobuf si
 *    validano qui, il dominio è uint8_t e non la conosce). Avvengono prima
 *    della materializzazione: la figura non viene creata;
 *  - la label (NULL, vuota, oltre GEO_FIGURE_LABEL_MAX) è lasciata a
 *    geo_figures_create (C10, UC-07): non si duplica il controllo;
 *  - esistenza dei punti, vertici duplicati, collinearità e ownership sono
 *    lasciati a geo_figures_add_face (C12): non si duplicano.
 *
 * Materializzazione nell'ordine del contratto (E04): creazione (label), facce
 * nell'ordine (traduzione dei vertex_ids uint64_t del mirror nei geo_point_id
 * del dominio), colori (figura come default, poi override di faccia sull'indice:
 * il dominio non ha id di faccia, A08). Su successo si rilegge il record dal
 * registro e lo si copia in out. Un errore su una faccia lascia la figura già
 * creata nel registro (atomicità fuori perimetro, STANDARD-C.md §1): è il
 * contratto dichiarato da E04. Lo stato di out su errore non è specificato
 * (STANDARD-C.md §4.3).
 */

/* Predicato di validazione del range dei canali (A08): un colore del contratto
 * è valido se ogni canale uint32 sta in [0,255]. */
static int color_in_range(const geo_contract_color *color)
{
    return color->r <= 255u && color->g <= 255u && color->b <= 255u;
}

geo_status geo_contract_figure_apply(const geo_contract_figure *fig,
                                     geo_figures *svc,
                                     geo_points *points,
                                     geo_owner_id owner,
                                     geo_figure_record *out)
{
    geo_figure_record rec;
    geo_face face_buf;
    size_t i;
    size_t j;
    geo_status st;

    if (fig == NULL || svc == NULL || points == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (fig->has_id == 0) {
        return GEO_ERR_INVALID_ARG;
    }

    /* Validazione di puro schema prima della materializzazione (E04): cap delle
     * facce, cap dei vertici di ogni faccia e canali dei colori. I rifiuti qui
     * lasciano il registro intatto (svc->count invariato). */
    if (fig->face_count > GEO_FACES_PER_FIGURE_MAX) {
        return GEO_ERR_INVALID_ARG;
    }
    if (fig->has_color && !color_in_range(&fig->color)) {
        return GEO_ERR_INVALID_ARG;
    }
    for (i = 0; i < fig->face_count; ++i) {
        const geo_contract_face *face = &fig->faces[i];
        if (face->vertex_count < 3 || face->vertex_count > GEO_FACE_VERTEX_MAX) {
            return GEO_ERR_INVALID_ARG;
        }
        if (face->has_color && !color_in_range(&face->color)) {
            return GEO_ERR_INVALID_ARG;
        }
    }

    /* Creazione della risorsa figura (UC-07, C10): valida label e cap del
     * registro e assegna l'id autoritativo. */
    st = geo_figures_create(svc, owner, fig->label, &rec);
    if (st != GEO_OK) {
        return st;
    }

    /* Facce nell'ordine (UC-08, C12): traduzione dei vertex_ids del mirror
     * (uint64_t) nei geo_point_id del dominio. Esistenza, duplicati,
     * collinearità e ownership sono gestiti da geo_figures_add_face. */
    for (i = 0; i < fig->face_count; ++i) {
        geo_point_id verts[GEO_FACE_VERTEX_MAX];
        for (j = 0; j < fig->faces[i].vertex_count; ++j) {
            verts[j].value = fig->faces[i].vertex_ids[j];
        }
        st = geo_figures_add_face(svc, points, rec.id, verts,
                                  fig->faces[i].vertex_count, &face_buf);
        if (st != GEO_OK) {
            return st;
        }
    }

    /* Colori (UC-14/15, C20): colore di figura come default per le facce, poi
     * gli override di faccia sull'indice nell'array della figura. */
    if (fig->has_color) {
        geo_color c;
        c.r = (uint8_t)fig->color.r;
        c.g = (uint8_t)fig->color.g;
        c.b = (uint8_t)fig->color.b;
        st = geo_figures_set_color(svc, rec.id, c);
        if (st != GEO_OK) {
            return st;
        }
    }
    for (i = 0; i < fig->face_count; ++i) {
        if (fig->faces[i].has_color) {
            geo_color c;
            c.r = (uint8_t)fig->faces[i].color.r;
            c.g = (uint8_t)fig->faces[i].color.g;
            c.b = (uint8_t)fig->faces[i].color.b;
            st = geo_figures_set_face_color(svc, rec.id, i, c);
            if (st != GEO_OK) {
                return st;
            }
        }
    }

    /* Record finale dal registro (id assegnato, label, owner, facce in ordine,
     * colori): la lettura per id è il presupposto di coerenza del mapping. */
    return geo_figures_get(svc, rec.id, out);
}
