#include "geo_points.h"
#include "geo_figures.h" /* definizione completa per il check dei riferimenti (A04) */

void geo_points_init(geo_points *svc)
{
    svc->next_id = 1;
    svc->count = 0;
}

/*
 * Creazione della risorsa punto (C04, coppia GREEN di C03). La validazione al
 * confine c'è già: delega a geo_point_create per le coordinate finite, check su
 * svc/out NULL. Qui il cuore del servizio: assegnazione dell'id opaco stabile
 * dal contatore (parte da 1, mai riusato), registrazione del punto nel registro
 * in memoria e copia del record completo in out. Superato GEO_POINTS_MAX la
 * creazione fallisce con GEO_ERR_INVALID_ARG (cap MVP, niente allocazioni).
 * Fuori perimetro: controllo ownership sulle mutazioni (C05/C07) e persistenza
 * oltre il registro (ramo D, porta repository). Lo stato di out su errore non è
 * specificato (STANDARD-C.md §4.3).
 */
geo_status geo_points_create(geo_points *svc, geo_owner_id owner,
                             double x, double y, double z,
                             geo_point_record *out)
{
    geo_point coords;
    geo_point_record rec;
    geo_status st;

    if (svc == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    st = geo_point_create(x, y, z, &coords);
    if (st != GEO_OK) {
        return st;
    }
    if (svc->count >= GEO_POINTS_MAX) {
        return GEO_ERR_INVALID_ARG;
    }

    rec.id.value = svc->next_id;
    rec.coords = coords;
    rec.owner = owner;
    svc->records[svc->count] = rec;
    svc->count += 1;
    svc->next_id += 1;
    *out = rec;
    return GEO_OK;
}

/*
 * Lettura per id (C04): ricerca lineare nel registro in memoria e copia del
 * record in out. Il registro è il punto di aggancio per la porta repository del
 * ramo D (D01-D05). Un id mai creato non è nel registro: GEO_ERR_NOT_FOUND
 * (A07: id non presente nel registro, come geo_figures_get a regime). La
 * lettura è il presupposto delle mutazioni successive (C05/C06, C07/C08).
 */
geo_status geo_points_get(const geo_points *svc, geo_point_id id,
                          geo_point_record *out)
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
    return GEO_ERR_NOT_FOUND;
}

/*
 * Spostamento della risorsa punto (C06, coppia GREEN di C05). Ordine fisso dei
 * controlli (A09/M4.3 di A15, anti-enumerazione): payload NULL, risoluzione per
 * id, ownership, poi validazione di dominio, poi la mutazione. Un id altrui con
 * coordinate non valide risponde come un id altrui (FOREIGN_OWNER nel dominio,
 * collassato su NOT_FOUND dal confine F12), non come un input non valido.
 *
 *  - svc NULL -> GEO_ERR_INVALID_ARG;
 *  - id assente nel registro -> GEO_ERR_NOT_FOUND (A07, mutazioni per id);
 *  - punto di un altro owner -> GEO_ERR_FOREIGN_OWNER (A09, secondo livello del
 *    modello di accesso a due livelli, X4 di A15);
 *  - coordinate non finite -> GEO_ERR_INVALID_ARG, delegando a geo_point_create
 *    che è la validazione di confine del value object (A06/M1.1): niente
 *    controllo duplicato qui;
 *  - successo: aggiornamento in place delle coordinate, preservando id e owner
 *    (A04: spostamento in place, id immutabile), senza riconvalidare la
 *    topologia delle figure referenzianti (A04/P5.3). Nessun effetto sugli
 *    altri punti del registro.
 * Su errore il punto resta invariato: nessun side effect (fail-secure, X3).
 */
geo_status geo_points_move(geo_points *svc, geo_owner_id owner, geo_point_id id,
                           double x, double y, double z)
{
    geo_point coords;
    geo_point_record *rec;
    geo_status st;
    size_t i;

    if (svc == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    rec = NULL;
    for (i = 0; i < svc->count; ++i) {
        if (svc->records[i].id.value == id.value) {
            rec = &svc->records[i];
            break;
        }
    }
    if (rec == NULL) {
        return GEO_ERR_NOT_FOUND;
    }

    /* Ownership prima della validazione di dominio (anti-enumerazione): un
     * punto altrui con coordinate non valide risponde come FOREIGN_OWNER. */
    if (rec->owner.value != owner.value) {
        return GEO_ERR_FOREIGN_OWNER;
    }

    st = geo_point_create(x, y, z, &coords);
    if (st != GEO_OK) {
        return st;
    }

    rec->coords = coords;
    return GEO_OK;
}

/*
 * Rimozione della risorsa punto (C08, coppia GREEN di C07). Implementa il
 * contratto del header:
 *  - payload NULL (servizio punti o figure) -> GEO_ERR_INVALID_ARG;
 *  - id assente nel registro -> GEO_ERR_NOT_FOUND (A07: mutazioni per id, come
 *    geo_figures_set_color);
 *  - punto referenziato da almeno una faccia di una figura -> rifiuto senza
 *    effetti collaterali, con il codice generico GEO_ERR_INVALID_ARG
 *    (STANDARD-C.md §4.3: A07 non ha un codice "in uso" nel catalogo);
 *  - altrimenti rimozione dal registro e GEO_OK.
 * Il check dei riferimenti (A04, rimozione protetta) scorre tutte le figure e
 * tutte le loro facce: la condivisione è ammessa solo fra figure dello stesso
 * proprietario (A04/A09) e l'invariante figura-punto di geo_figures_add_face
 * garantisce che un punto di un owner non sia referenziato da una figura di un
 * altro owner, quindi lo scan completo senza filtro owner è sufficiente. La
 * rimozione compatta l'array spostando a sinistra i record successivi:
 * preserva l'ordine relativo e non tocca gli altri punti.
 */
geo_status geo_points_delete(geo_points *svc, geo_figures *figs, geo_point_id id)
{
    geo_point_record *rec;
    size_t idx;
    size_t i;
    size_t j;

    if (svc == NULL || figs == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    rec = NULL;
    for (i = 0; i < svc->count; ++i) {
        if (svc->records[i].id.value == id.value) {
            rec = &svc->records[i];
            break;
        }
    }
    if (rec == NULL) {
        return GEO_ERR_NOT_FOUND;
    }

    /* Rimozione protetta (A04): se il punto è referenziato da una faccia, la
     * rimozione è rifiutata prima di toccare il registro. */
    for (i = 0; i < figs->count; ++i) {
        const geo_figure_record *fig = &figs->records[i];
        for (j = 0; j < fig->face_count; ++j) {
            const geo_face *face = &fig->faces[j];
            size_t k;
            for (k = 0; k < face->vertex_count; ++k) {
                if (face->vertex_ids[k].value == id.value) {
                    return GEO_ERR_INVALID_ARG;
                }
            }
        }
    }

    /* Rimozione dal registro: compatta l'array preservando l'ordine relativo
     * dei punti rimanenti. */
    idx = (size_t)(rec - svc->records);
    for (i = idx; i + 1 < svc->count; ++i) {
        svc->records[i] = svc->records[i + 1];
    }
    svc->count -= 1;
    return GEO_OK;
}
