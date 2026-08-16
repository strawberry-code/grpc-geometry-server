#ifndef GEO_POINTS_H
#define GEO_POINTS_H

/*
 * Servizio punti: creazione della risorsa punto (nodi C03/C04).
 *
 * Il punto del dominio (geo_point, C01/C02) è un value object di coordinate.
 * Il punto come risorsa (A04, A09) aggiunge un id opaco stabile assegnato dal
 * server e l'owner che lo possiede. Questo modulo è il servizio che crea la
 * risorsa: valida le coordinate al confine (delegando a geo_point_create),
 * assegna l'id, registra il punto nel registro del servizio e restituisce il
 * record completo (id, coordinate, owner).
 *
 * Persistenza: al livello del dominio il servizio tiene un registro in memoria
 * (GEO_POINTS_MAX, cap MVP) che permette di ritrovare il punto per id con
 * geo_points_get. È il punto di aggancio per la porta repository del ramo D
 * (D01-D05): quando la porta esiste, il servizio delega la persistenza al
 * repository invece che al registro interno. Lo spostamento (C05/C06) e la
 * rimozione (C07/C08) consumano la stessa lettura per id.
 *
 * Concorrenza: il dominio è a thread singolo (STANDARD-C.md §1), il registro
 * non richiede lock.
 */

#include "geo_common.h" /* geo_owner_id (A09), condiviso con le figure (C09) */
#include "geo_point.h"
#include <stddef.h>
#include <stdint.h>

/* Id opaco del punto (A04), assegnato dal server. Opaco: il client non deve
 * interpretarne il valore, solo restituirlo nelle mutazioni successive. */
typedef struct geo_point_id {
    uint64_t value;
} geo_point_id;

/* Risorsa punto (A04): id opaco stabile assegnato dal server, coordinate
 * finite (geo_point), owner_id. Le coordinate sono costruite con
 * geo_point_create, quindi finite per costruzione. */
typedef struct geo_point_record {
    geo_point_id id;
    geo_point coords;
    geo_owner_id owner;
} geo_point_record;

/* Registro in memoria del servizio (MVP). Cap fisso per evitare allocazioni:
 * il dominio non ha ancora un percorso di errore NOMEM nel minimo attuale
 * (la nomenclatura completa è di A07). Superato il cap la creazione fallisce
 * con GEO_ERR_INVALID_ARG. */
#define GEO_POINTS_MAX 1024

typedef struct geo_points {
    uint64_t next_id; /* prossimo id da assegnare, parte da 1 */
    size_t count;     /* punti registrati */
    geo_point_record records[GEO_POINTS_MAX];
} geo_points;

/* Inizializza il servizio: azzera il registro e prepara l'assegnazione id. */
void geo_points_init(geo_points *svc);

/*
 * Crea la risorsa punto per l'utente owner con coordinate (x, y, z).
 *
 * Contratto (UC-03 da A02; A04, A06, A09):
 *  - svc e out non devono essere NULL (GEO_ERR_INVALID_ARG);
 *  - le coordinate devono essere finite (geo_point_create, GEO_ERR_INVALID_ARG
 *    su NaN/±Inf);
 *  - su successo assegna al punto un id opaco stabile non zero, registra il
 *    punto come risorsa di owner e copia il record completo in out;
 *  - superato GEO_POINTS_MAX fallisce con GEO_ERR_INVALID_ARG.
 * Lo stato di out su errore non è specificato (STANDARD-C.md §4.3).
 */
geo_status geo_points_create(geo_points *svc, geo_owner_id owner,
                             double x, double y, double z,
                             geo_point_record *out);

/*
 * Restituisce il punto registrato con l'id dato: copia il record in out e
 * restituisce GEO_OK se esiste, altrimenti GEO_ERR_NOT_FOUND (A07: id non
 * presente nel registro). svc e out non devono essere NULL. La lettura è il
 * presupposto delle mutazioni successive (C05/C06, C07/C08).
 */
geo_status geo_points_get(const geo_points *svc, geo_point_id id,
                          geo_point_record *out);

/*
 * Sposta la risorsa punto con l'id dato alle coordinate (x, y, z) per l'utente
 * owner (UC-04 da A02; A04, A06, A09).
 *
 * Contratto:
 *  - svc non deve essere NULL (GEO_ERR_INVALID_ARG);
 *  - l'id deve esistere nel registro: id non registrato -> GEO_ERR_NOT_FOUND
 *    (A07, P1.1 di A15);
 *  - il punto deve appartenere a owner: punto di un altro utente ->
 *    GEO_ERR_FOREIGN_OWNER (A09). È la verifica ownership del servizio, secondo
 *    livello del modello di accesso a due livelli (X4 di A15): al confine gRPC
 *    (F12) il codice collassa su NOT_FOUND, qui resta semanticamente distinto
 *    per log e test di dominio;
 *  - le nuove coordinate devono essere finite (geo_point_create,
 *    GEO_ERR_INVALID_ARG su NaN/±Inf, A06/M1.1 di A15);
 *  - l'ordine dei controlli è fisso (A09/M4.3 di A15, anti-enumerazione):
 *    risoluzione e ownership prima della validazione di dominio, poi la
 *    mutazione. Un id altrui con coordinate non valide risponde come un id
 *    altrui (FOREIGN_OWNER), che al confine è identico a un id inesistente;
 *  - su successo aggiorna in place le coordinate del record, preservando id e
 *    owner (A04: spostamento in place, id immutabile). Non riconvalida la
 *    topologia delle figure referenzianti (A04): la degenerazione emerge al
 *    calcolo (P5.3 di A15). Nessun effetto sugli altri punti del registro.
 * Su errore il punto resta invariato: nessuna operazione eseguita e nessun side
 * effect (fail-secure, X3 di A15).
 *
 * Fuori perimetro: la persistenza oltre il registro è del ramo D (D01-D05); la
 * verifica ownership del dominio non sostituisce la guardia F12 al confine
 * (doppia verifica di accesso, X4 di A15).
 */
geo_status geo_points_move(geo_points *svc, geo_owner_id owner, geo_point_id id,
                           double x, double y, double z);

/*
 * Servizio figure in avanti (C07/C08): geo_points_delete riceve il registro
 * figure per verificare che il punto non sia referenziato da alcuna faccia
 * (A04, rimozione protetta). Forward declaration per evitare il ciclo di
 * include: geo_figures.h include geo_points.h, quindi qui basta il nome del
 * tipo, che la definizione completa in geo_figures.h completa.
 */
typedef struct geo_figures geo_figures;

/*
 * Rimuove la risorsa punto con l'id dato (UC-05 da A02; A04, A07).
 *
 * Contratto:
 *  - svc e figs non devono essere NULL (GEO_ERR_INVALID_ARG);
 *  - l'id deve esistere nel registro: id non registrato -> GEO_ERR_NOT_FOUND
 *    (A07: mutazioni per id, come geo_figures_set_color);
 *  - il punto non deve essere referenziato da alcuna faccia di alcuna figura
 *    del registro figs (A04, rimozione protetta): se referenziato, la rimozione
 *    è rifiutata con un errore di dominio generico (GEO_ERR_INVALID_ARG,
 *    STANDARD-C.md §4.3: A07 non ha un codice "in uso" nel catalogo) e senza
 *    effetti collaterali: il punto resta nel registro e le figure restano
 *    intatte;
 *  - su successo rimuove il punto dal registro (l'id non è più ritrovabile con
 *    geo_points_get) e restituisce GEO_OK. Nessun effetto sugli altri punti.
 * Lo stato del punto su errore non è specificato (STANDARD-C.md §4.3).
 *
 * Fuori perimetro: il controllo che il chiamante possieda il punto è del
 * confine gRPC (F12), non del dominio. La persistenza oltre il registro è del
 * ramo D (D01-D05).
 */
geo_status geo_points_delete(geo_points *svc, geo_figures *figs, geo_point_id id);

#endif /* GEO_POINTS_H */
