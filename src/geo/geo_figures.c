#include "geo_figures.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

void geo_figures_init(geo_figures *svc)
{
    svc->next_id = 1;
    svc->count = 0;
}

/*
 * Creazione della risorsa figura (C10, coppia GREEN di C09). La validazione al
 * confine c'è già: svc/label/out NULL, label vuota o oltre GEO_FIGURE_LABEL_MAX.
 * Qui il cuore del servizio: assegnazione dell'id opaco stabile dal contatore
 * (parte da 1, mai riusato), registrazione della figura nel registro in memoria
 * e copia del record completo in out. Superato GEO_FIGURES_MAX la creazione
 * fallisce con GEO_ERR_INVALID_ARG (cap MVP, niente allocazioni).
 * Fuori perimetro: punti e facce (C11/C12), ownership sulle mutazioni
 * (F11/F12) e persistenza oltre il registro (ramo D, porta repository).
 * Lo stato di out su errore non è specificato (STANDARD-C.md §4.3).
 */
geo_status geo_figures_create(geo_figures *svc, geo_owner_id owner,
                              const char *label, geo_figure_record *out)
{
    geo_figure_record rec;
    size_t len;

    if (svc == NULL || label == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (label[0] == '\0') {
        return GEO_ERR_INVALID_ARG;
    }
    len = strlen(label);
    if (len > GEO_FIGURE_LABEL_MAX) {
        return GEO_ERR_INVALID_ARG;
    }
    if (svc->count >= GEO_FIGURES_MAX) {
        return GEO_ERR_INVALID_ARG;
    }

    rec.id.value = svc->next_id;
    memcpy(rec.label, label, len + 1); /* include il terminatore */
    rec.owner = owner;
    rec.has_color = false; /* la figura nasce senza colore: si assegna con C20 */
    rec.face_count = 0; /* la figura nasce vuota: le facce arrivano con C12 */
    svc->records[svc->count] = rec;
    svc->count += 1;
    svc->next_id += 1;
    *out = rec;
    return GEO_OK;
}

/*
 * Lettura per id (C10): ricerca lineare nel registro in memoria e copia del
 * record in out. Il registro è il punto di aggancio per la porta repository del
 * ramo D (D06/D07). Un id mai creato non è nel registro: GEO_ERR_INVALID_ARG.
 * La lettura è il presupposto delle mutazioni successive (C11/C12).
 */
geo_status geo_figures_get(const geo_figures *svc, geo_figure_id id,
                           geo_figure_record *out)
{
    size_t i;

    if (svc == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    for (i = 0; i < svc->count; ++i) {
        if (svc->records[i].id.value == id.value) {
            *out = svc->records[i];
            return GEO_OK;
        }
    }
    return GEO_ERR_INVALID_ARG;
}

/*
 * Predicato di degenerazione del primo triangolo di ventaglio (A06, GEO_EPS):
 * vero se |u x v| <= GEO_EPS * |u| * |v|, con u e v i lati dal vertice di
 * ventaglio p0 verso p1 e p2. Copre anche i vertici coincidenti: un lato zero
 * azzera il prodotto. Le coordinate sono finite per costruzione
 * (geo_point_create rifiuta NaN e Inf al confine).
 */
static int fan_triangle_degenerate(const geo_point *p0, const geo_point *p1,
                                   const geo_point *p2)
{
    double ux = p1->x - p0->x;
    double uy = p1->y - p0->y;
    double uz = p1->z - p0->z;
    double vx = p2->x - p0->x;
    double vy = p2->y - p0->y;
    double vz = p2->z - p0->z;
    double cross_x = uy * vz - uz * vy;
    double cross_y = uz * vx - ux * vz;
    double cross_z = ux * vy - uy * vx;

    return sqrt(cross_x * cross_x + cross_y * cross_y + cross_z * cross_z) <=
           GEO_EPS * sqrt(ux * ux + uy * uy + uz * uz) *
                    sqrt(vx * vx + vy * vy + vz * vz);
}

/*
 * Aggiunta di una faccia orientata (C12, coppia GREEN di C11). Implementa i
 * controlli del contratto nel header: payload NULL, esistenza della figura,
 * vertex_count in [3, GEO_FACE_VERTEX_MAX], cap facce, esistenza dei punti nel
 * registro (UC-08), ownership condivisa figura-punto (A09), nessun vertice
 * duplicato e primo triangolo di ventaglio non collineare (A06, GEO_EPS). Su
 * successo registra la faccia nel record della figura preservando l'ordine dei
 * vertici (l'ordine è l'orientamento, A03) e ne copia il contenuto in out.
 * Tutti i rifiuti usano il codice generico GEO_ERR_INVALID_ARG
 * (STANDARD-C.md §4.3): la nomenclatura specifica degli errori è di A07. Lo
 * stato di out su errore non è specificato (STANDARD-C.md §4.3).
 * Fuori perimetro: la degenerazione dei triangoli di ventaglio oltre il primo e
 * la validazione topologica della mesh sono di C13/C14/C15; il controllo che il
 * chiamante possieda la figura è del confine gRPC (F12).
 */
geo_status geo_figures_add_face(geo_figures *svc, geo_points *points,
                                geo_figure_id figure,
                                const geo_point_id *vertex_ids,
                                size_t vertex_count, geo_face *out)
{
    geo_figure_record *fig;
    geo_point_record recs[GEO_FACE_VERTEX_MAX];
    geo_face face;
    size_t i;
    size_t j;

    if (svc == NULL || points == NULL || vertex_ids == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    fig = NULL;
    for (i = 0; i < svc->count; ++i) {
        if (svc->records[i].id.value == figure.value) {
            fig = &svc->records[i];
            break;
        }
    }
    if (fig == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    if (vertex_count < 3 || vertex_count > GEO_FACE_VERTEX_MAX) {
        return GEO_ERR_INVALID_ARG;
    }
    if (fig->face_count >= GEO_FACES_PER_FIGURE_MAX) {
        return GEO_ERR_INVALID_ARG;
    }

    /* Esistenza del punto nel registro (UC-08) e ownership condivisa
     * figura-punto (A09, invariante). */
    for (i = 0; i < vertex_count; ++i) {
        if (geo_points_get(points, vertex_ids[i], &recs[i]) != GEO_OK) {
            return GEO_ERR_INVALID_ARG;
        }
        if (recs[i].owner.value != fig->owner.value) {
            return GEO_ERR_INVALID_ARG;
        }
    }

    /* Vertici duplicati nella stessa faccia (A03: faccia degenere). */
    for (i = 0; i < vertex_count; ++i) {
        for (j = i + 1; j < vertex_count; ++j) {
            if (vertex_ids[i].value == vertex_ids[j].value) {
                return GEO_ERR_INVALID_ARG;
            }
        }
    }

    /* Primo triangolo di ventaglio non collineare (A06): i primi tre vertici
     * fissano l'orientamento della faccia. */
    if (fan_triangle_degenerate(&recs[0].coords, &recs[1].coords,
                                &recs[2].coords)) {
        return GEO_ERR_INVALID_ARG;
    }

    face.vertex_count = vertex_count;
    for (i = 0; i < vertex_count; ++i) {
        face.vertex_ids[i] = vertex_ids[i];
    }
    face.has_color = false; /* la faccia nasce senza override: si assegna con C20 */
    fig->faces[fig->face_count] = face;
    fig->face_count += 1;
    *out = face;
    return GEO_OK;
}

/* Cap degli spigoli distinti della mappa topologica (C14): ogni faccia
 * contribuisce al più GEO_FACE_VERTEX_MAX spigoli (anello chiuso), quindi gli
 * spigoli distinti di una figura sono al più facce * vertici. Array a dimensione
 * fissa, coerente con la politica senza allocazioni del dominio (MVP). */
#define GEO_TOPOLOGY_EDGE_MAX (GEO_FACES_PER_FIGURE_MAX * GEO_FACE_VERTEX_MAX)

/* Spigolo della mappa topologica: coppia di vertici canonicalizzata (lo < hi),
 * con il conteggio delle facce che lo condividono e il verso di percorrenza
 * delle prime due occorrenze (true = da lo a hi). Il verso permette di rilevare
 * l'orientamento incoerente (A03): due facce adiacenti di una mesh chiusa
 * devono percorrere lo spigolo in versi opposti. Quando la terza occorrenza
 * arriva, count è già 2 e la funzione la rifiuta subito come non-manifold,
 * quindi dir[2] basta. */
typedef struct topology_edge {
    uint64_t lo;
    uint64_t hi;
    size_t count;
    bool dir[2];
} topology_edge;

/*
 * Validazione topologica (C14, coppia GREEN di C13). Implementa il contratto
 * del header: payload NULL e figura inesistente -> GEO_ERR_INVALID_ARG, figura
 * vuota o faccia con un triangolo di ventaglio degenere -> GEO_ERR_DEGENERATE,
 * spigolo non-manifold / bordo aperto su mesh di più di una faccia /
 * orientamento incoerente su mesh chiusa -> GEO_ERR_TOPOLOGY. Su successo
 * scrive in out_kind la classe: SOLID per una mesh chiusa e coerentemente
 * orientata, PLANAR_OPEN per una figura piana aperta (nel MVP, una faccia
 * singola; A03).
 *
 * Passi (A03, A06):
 *  1. degenerazione: si risolvono i vertici di ogni faccia a coordinate via
 *     geo_points_get e si verificano tutti i triangoli di ventaglio
 *     (v0, vi, vi+1) col predicato di A06 (fan_triangle_degenerate). add_face
 *     valida solo il primo triangolo (C12), quindi i ventaglio successivi
 *     possono arrivare qui degeneri e vanno rifiutati.
 *  2. mappa degli spigoli: per ogni faccia, coppie consecutive di vertici con
 *     chiusura dell'anello, canonicalizzate come (lo, hi) con il verso di
 *     percorrenza. Ricerca lineare sull'array: al più 32 spigoli, il costo
 *     quadratico è trascurabile sul cap MVP.
 *  3. esiti: uno spigolo condiviso da più di due facce è non-manifold; uno
 *     condiviso da una sola faccia su una mesh di più di una faccia è bordo
 *     aperto; su una mesh chiusa uno spigolo percorso nello stesso verso da
 *     entrambe le facce è orientamento incoerente.
 */
geo_status geo_figures_validate_topology(const geo_figures *svc,
                                         const geo_points *points,
                                         geo_figure_id figure,
                                         geo_topology_kind *out_kind)
{
    topology_edge edges[GEO_TOPOLOGY_EDGE_MAX];
    const geo_figure_record *fig = NULL;
    geo_point_record verts[GEO_FACE_VERTEX_MAX];
    size_t edge_count = 0;
    size_t face_count;
    size_t i;
    size_t j;

    if (svc == NULL || points == NULL || out_kind == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    for (i = 0; i < svc->count; ++i) {
        if (svc->records[i].id.value == figure.value) {
            fig = &svc->records[i];
            break;
        }
    }
    if (fig == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    face_count = fig->face_count;
    if (face_count == 0) {
        return GEO_ERR_DEGENERATE;
    }

    /* Passo 1: degenerazione dei triangoli di ventaglio (A06). */
    for (i = 0; i < face_count; ++i) {
        const geo_face *face = &fig->faces[i];
        for (j = 0; j < face->vertex_count; ++j) {
            if (geo_points_get(points, face->vertex_ids[j], &verts[j]) != GEO_OK) {
                return GEO_ERR_INVALID_ARG;
            }
        }
        for (j = 1; j + 1 < face->vertex_count; ++j) {
            if (fan_triangle_degenerate(&verts[0].coords, &verts[j].coords,
                                        &verts[j + 1].coords)) {
                return GEO_ERR_DEGENERATE;
            }
        }
    }

    /* Passo 2: mappa degli spigoli (coppie consecutive con chiusura). */
    for (i = 0; i < face_count; ++i) {
        const geo_face *face = &fig->faces[i];
        for (j = 0; j < face->vertex_count; ++j) {
            uint64_t a = face->vertex_ids[j].value;
            uint64_t b = face->vertex_ids[(j + 1) % face->vertex_count].value;
            uint64_t lo = (a < b) ? a : b;
            uint64_t hi = (a < b) ? b : a;
            bool lo_to_hi = (a == lo);
            size_t k;
            topology_edge *e = NULL;

            for (k = 0; k < edge_count; ++k) {
                if (edges[k].lo == lo && edges[k].hi == hi) {
                    e = &edges[k];
                    break;
                }
            }
            if (e == NULL) {
                e = &edges[edge_count];
                e->lo = lo;
                e->hi = hi;
                e->count = 0;
                edge_count += 1;
            }
            if (e->count >= 2) {
                return GEO_ERR_TOPOLOGY; /* terza occorrenza: non-manifold */
            }
            e->dir[e->count] = lo_to_hi;
            e->count += 1;
        }
    }

    /* Passo 3: bordo aperto e orientamento (A03). Dopo il passo 2 ogni spigolo
     * ha count 1 o 2 (la terza occorrenza viene rifiutata al volo). */
    for (i = 0; i < edge_count; ++i) {
        if (edges[i].count == 1) {
            if (face_count > 1) {
                return GEO_ERR_TOPOLOGY; /* bordo aperto su mesh non planare */
            }
        } else { /* count == 2: orientamento fra le due facce adiacenti */
            if (edges[i].dir[0] == edges[i].dir[1]) {
                return GEO_ERR_TOPOLOGY;
            }
        }
    }

    if (face_count == 1) {
        *out_kind = GEO_TOPOLOGY_PLANAR_OPEN;
    } else {
        *out_kind = GEO_TOPOLOGY_SOLID;
    }
    return GEO_OK;
}

/*
 * Calcolo del volume (C16, coppia GREEN di C15). Implementa il contratto del
 * header: payload NULL e figura inesistente -> GEO_ERR_INVALID_ARG; poi
 * geo_figures_validate_topology, di cui si propagano gli esiti
 * (GEO_ERR_DEGENERATE per figura vuota o faccia con un triangolo di ventaglio
 * degenere, GEO_ERR_TOPOLOGY per bordo aperto / spigolo non-manifold /
 * orientamento incoerente). La classe PLANAR_OPEN (nel MVP il triangolo) ->
 * GEO_ERR_VOLUME_NOT_COMPUTABLE: l'area è regolare ma il volume non ha senso
 * (A05/A07). Per SOLID somma i tetraedri firmati: per ogni triangolo della mesh
 * triangolata a ventaglio dal primo vertice di ogni faccia, il contributo è un
 * sesto del prodotto misto dei tre vertici (teorema della divergenza, A05); il
 * valore assoluto della somma è il volume, che tollera l'orientamento interno
 * coerente (normali entranti, A03). isfinite sul risultato al confine ->
 * GEO_ERR_OVERFLOW (A06): un overflow intermedio diventa errore visibile, non
 * un valore non finito restituito in silenzio. Nessun check nei loop interni:
 * le coordinate sono finite per costruzione (geo_point_create le rifiuta al
 * confine) e la validazione topologica ha già risolto tutti i vertici.
 */
geo_status geo_figures_measure_volume(const geo_figures *svc,
                                      const geo_points *points,
                                      geo_figure_id figure, double *out)
{
    const geo_figure_record *fig = NULL;
    geo_topology_kind kind;
    geo_point_record verts[GEO_FACE_VERTEX_MAX];
    geo_status status;
    double total = 0.0;
    size_t i;
    size_t j;

    if (svc == NULL || points == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    for (i = 0; i < svc->count; ++i) {
        if (svc->records[i].id.value == figure.value) {
            fig = &svc->records[i];
            break;
        }
    }
    if (fig == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    status = geo_figures_validate_topology(svc, points, figure, &kind);
    if (status != GEO_OK) {
        return status;
    }
    if (kind == GEO_TOPOLOGY_PLANAR_OPEN) {
        return GEO_ERR_VOLUME_NOT_COMPUTABLE;
    }

    /* kind == GEO_TOPOLOGY_SOLID: somma firmata dei tetraedri (A05). */
    for (i = 0; i < fig->face_count; ++i) {
        const geo_face *face = &fig->faces[i];
        for (j = 0; j < face->vertex_count; ++j) {
            if (geo_points_get(points, face->vertex_ids[j], &verts[j]) != GEO_OK) {
                return GEO_ERR_INVALID_ARG;
            }
        }
        for (j = 1; j + 1 < face->vertex_count; ++j) {
            const geo_point *a = &verts[0].coords;
            const geo_point *b = &verts[j].coords;
            const geo_point *c = &verts[j + 1].coords;
            double cross_x = b->y * c->z - b->z * c->y;
            double cross_y = b->z * c->x - b->x * c->z;
            double cross_z = b->x * c->y - b->y * c->x;
            total += (a->x * cross_x + a->y * cross_y + a->z * cross_z) / 6.0;
        }
    }

    total = fabs(total);
    if (!isfinite(total)) {
        return GEO_ERR_OVERFLOW;
    }
    *out = total;
    return GEO_OK;
}

/*
 * Calcolo dell'area (C18, coppia GREEN di C17). Implementa il contratto del
 * header: payload NULL e figura inesistente -> GEO_ERR_INVALID_ARG; poi
 * geo_figures_validate_topology, di cui si propagano gli esiti
 * (GEO_ERR_DEGENERATE per figura vuota o faccia con un triangolo di ventaglio
 * degenere, GEO_ERR_TOPOLOGY per bordo aperto / spigolo non-manifold /
 * orientamento incoerente). L'area è regolare in entrambe le classi
 * (SOLID e PLANAR_OPEN, A05/A07): per ogni faccia somma le aree dei triangoli
 * di ventaglio dal primo vertice, area = 0.5 * |u x v| (A05). Il modulo del
 * prodotto vettoriale è sempre non negativo, quindi la somma è positiva senza
 * bisogno del valore assoluto finale (a differenza del volume, che somma
 * contributi firmati). isfinite sul risultato al confine -> GEO_ERR_OVERFLOW
 * (A06): un overflow intermedio diventa errore visibile, non un valore non
 * finito restituito in silenzio. Nessun check nei loop interni: le coordinate
 * sono finite per costruzione (geo_point_create le rifiuta al confine) e la
 * validazione topologica ha già risolto tutti i vertici.
 */
geo_status geo_figures_measure_area(const geo_figures *svc,
                                    const geo_points *points,
                                    geo_figure_id figure, double *out)
{
    const geo_figure_record *fig = NULL;
    geo_topology_kind kind;
    geo_point_record verts[GEO_FACE_VERTEX_MAX];
    geo_status status;
    double total = 0.0;
    size_t i;
    size_t j;

    if (svc == NULL || points == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    for (i = 0; i < svc->count; ++i) {
        if (svc->records[i].id.value == figure.value) {
            fig = &svc->records[i];
            break;
        }
    }
    if (fig == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    status = geo_figures_validate_topology(svc, points, figure, &kind);
    if (status != GEO_OK) {
        return status;
    }
    /* kind è SOLID o PLANAR_OPEN: entrambe hanno area regolare (A05), il
     * valore non discrimina qui (a differenza del volume, che rifiuta
     * PLANAR_OPEN con GEO_ERR_VOLUME_NOT_COMPUTABLE). */

    /* Somma delle aree dei triangoli di ventaglio dal primo vertice (A05). */
    for (i = 0; i < fig->face_count; ++i) {
        const geo_face *face = &fig->faces[i];
        for (j = 0; j < face->vertex_count; ++j) {
            if (geo_points_get(points, face->vertex_ids[j], &verts[j]) != GEO_OK) {
                return GEO_ERR_INVALID_ARG;
            }
        }
        for (j = 1; j + 1 < face->vertex_count; ++j) {
            const geo_point *p0 = &verts[0].coords;
            const geo_point *p1 = &verts[j].coords;
            const geo_point *p2 = &verts[j + 1].coords;
            double ux = p1->x - p0->x;
            double uy = p1->y - p0->y;
            double uz = p1->z - p0->z;
            double vx = p2->x - p0->x;
            double vy = p2->y - p0->y;
            double vz = p2->z - p0->z;
            double cross_x = uy * vz - uz * vy;
            double cross_y = uz * vx - ux * vz;
            double cross_z = ux * vy - uy * vx;
            total += 0.5 * sqrt(cross_x * cross_x + cross_y * cross_y +
                                cross_z * cross_z);
        }
    }

    if (!isfinite(total)) {
        return GEO_ERR_OVERFLOW;
    }
    *out = total;
    return GEO_OK;
}

/*
 * Assegnazione del colore di figura (C20, coppia GREEN di C19). Implementa il
 * contratto di UC-14/A08: servizio NULL -> GEO_ERR_INVALID_ARG, figura non nel
 * registro -> GEO_ERR_NOT_FOUND (A07: mutazioni per id), altrimenti scrive
 * has_color/color sul record della figura. Il colore non si valida: i canali
 * sono uint8_t, il range [0,255] è garantito per costruzione; la validazione
 * dei uint32 del protobuf è dell'adapter (E07), non del dominio. Il controllo
 * che il chiamante possieda la figura è del confine gRPC (F12).
 */
geo_status geo_figures_set_color(geo_figures *svc, geo_figure_id figure,
                                 geo_color color)
{
    geo_figure_record *fig;
    size_t i;

    if (svc == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    fig = NULL;
    for (i = 0; i < svc->count; ++i) {
        if (svc->records[i].id.value == figure.value) {
            fig = &svc->records[i];
            break;
        }
    }
    if (fig == NULL) {
        return GEO_ERR_NOT_FOUND;
    }

    fig->has_color = true;
    fig->color = color;
    return GEO_OK;
}

/*
 * Assegnazione del colore di faccia come override (C20, coppia GREEN di C19).
 * Implementa il contratto di UC-15/A08: servizio NULL -> GEO_ERR_INVALID_ARG,
 * figura non nel registro -> GEO_ERR_NOT_FOUND (A07), face_index fuori dalle
 * facce esistenti della figura (>= face_count) -> GEO_ERR_NOT_FOUND (A08:
 * faccia inesistente), altrimenti scrive has_color/color su faces[face_index].
 * Nessuna validazione di range sul colore (uint8_t, garantito per costruzione);
 * il controllo di ownership della figura è del confine gRPC (F12).
 */
geo_status geo_figures_set_face_color(geo_figures *svc, geo_figure_id figure,
                                      size_t face_index, geo_color color)
{
    geo_figure_record *fig;
    size_t i;

    if (svc == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    fig = NULL;
    for (i = 0; i < svc->count; ++i) {
        if (svc->records[i].id.value == figure.value) {
            fig = &svc->records[i];
            break;
        }
    }
    if (fig == NULL) {
        return GEO_ERR_NOT_FOUND;
    }

    if (face_index >= fig->face_count) {
        return GEO_ERR_NOT_FOUND;
    }

    fig->faces[face_index].has_color = true;
    fig->faces[face_index].color = color;
    return GEO_OK;
}
