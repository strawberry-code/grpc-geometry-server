#ifndef GEO_FIGURES_H
#define GEO_FIGURES_H

/*
 * Servizio figure: creazione della risorsa figura (nodi C09/C10).
 *
 * La figura del dominio (A03) è una B-rep generica: punti più facce orientate,
 * costruita esplicitamente punto per punto e faccia per faccia. La creazione
 * (UC-07 da A02) non costruisce ancora né punti né facce: crea la figura vuota,
 * le assegna un id opaco stabile, la registra come risorsa dell'utente owner e
 * vi associa i metadati.
 *
 * Metadati: nel MVP la figura porta una label testuale, l'unico "metadato" che
 * UC-07 valida alla creazione. Contratto: label non NULL, non vuota e lunga al
 * più GEO_FIGURE_LABEL_MAX. La superficie esatta dei campi del protobuf figure
 * è di E05; qui c'è il minimo che il dominio richiede per creare e
 * identificare la figura. Punti e facce della figura arrivano con le coppie
 * successive (C11/C12).
 *
 * Persistenza: al livello del dominio il servizio tiene un registro in memoria
 * (GEO_FIGURES_MAX, cap MVP) che permette di ritrovare la figura per id con
 * geo_figures_get. È il punto di aggancio per la porta repository del ramo D
 * (D06/D07): quando la porta esiste, il servizio delega la persistenza al
 * repository invece che al registro interno.
 *
 * Concorrenza: il dominio è a thread singolo (STANDARD-C.md §1), il registro
 * non richiede lock.
 */

#include "geo_common.h" /* geo_owner_id (A09), geo_color (A08) */
#include "geo_point.h"  /* geo_status, STANDARD-C.md §4.3 */
#include "geo_points.h" /* geo_point_id, geo_points (C11/C12) */

#include <stdbool.h> /* bool has_color (A08) */
#include <stddef.h>
#include <stdint.h>

/* Lunghezza massima della label della figura (metadato, UC-07), terminatore
 * escluso. Il record riserva GEO_FIGURE_LABEL_MAX + 1 byte. */
#define GEO_FIGURE_LABEL_MAX 64

/* Registro in memoria del servizio (MVP). Cap fisso per evitare allocazioni,
 * coerente con geo_points (GEO_POINTS_MAX). Superato il cap la creazione
 * fallisce con GEO_ERR_INVALID_ARG. */
#define GEO_FIGURES_MAX 1024

/* Id opaco della figura (A09, A03), assegnato dal server. Opaco: il client non
 * deve interpretarne il valore, solo restituirlo nelle mutazioni successive. */
typedef struct geo_figure_id {
    uint64_t value;
} geo_figure_id;

/* Cap del numero di vertici di una faccia (MVP): triangoli (3) e quads (4) dal
 * catalogo A03 (cubo, tetraedro, triangolo); oltre è fuori MVP. */
#define GEO_FACE_VERTEX_MAX 4

/* Cap del numero di facce per figura (MVP): cubo 6, tetraedro 4, triangolo 1
 * (A03). Cap fisso con margine, coerente con la politica senza allocazioni. */
#define GEO_FACES_PER_FIGURE_MAX 8

/* Faccia orientata (A03): sequenza ordinata di riferimenti a punti esistenti
 * della figura; l'ordine dei vertici definisce l'orientamento. I riferimenti
 * sono id opachi di punti (A04), che devono appartenere all'owner della figura
 * (A09, invariante figura-punto). has_color/color (A08): override di faccia,
 * presente se assegnato con geo_figures_set_face_color (UC-15); prevale sul
 * colore di figura. */
typedef struct geo_face {
    size_t vertex_count;                          /* vertici effettivi, 3..GEO_FACE_VERTEX_MAX */
    geo_point_id vertex_ids[GEO_FACE_VERTEX_MAX]; /* ordine = orientamento */
    bool has_color;                               /* override di faccia presente (A08) */
    geo_color color;                              /* RGB, prevale sul colore di figura (UC-15) */
} geo_face;

/* Risorsa figura (A03, A09): id opaco stabile, metadati (label), owner_id e
 * le facce orientate aggiunte (C11/C12). La label è scritta con il terminatore,
 * quindi i 64 caratteri utili più il byte nullo. Alla creazione la figura è
 * vuota (face_count 0); le facce si aggiungono con geo_figures_add_face.
 * has_color/color (A08): colore di figura assegnato con geo_figures_set_color
 * (UC-14), default per le facce senza override proprio. */
typedef struct geo_figure_record {
    geo_figure_id id;
    char label[GEO_FIGURE_LABEL_MAX + 1];
    geo_owner_id owner;
    bool has_color;                             /* colore di figura presente (A08) */
    geo_color color;                            /* RGB, default per le facce senza override (UC-14) */
    size_t face_count;                          /* facce aggiunte, 0 alla creazione */
    geo_face faces[GEO_FACES_PER_FIGURE_MAX];
} geo_figure_record;

/* Servizio figure in memoria (MVP). */
typedef struct geo_figures {
    uint64_t next_id; /* prossimo id da assegnare, parte da 1 */
    size_t count;     /* figure registrate */
    geo_figure_record records[GEO_FIGURES_MAX];
} geo_figures;

/* Inizializza il servizio: azzera il registro e prepara l'assegnazione id. */
void geo_figures_init(geo_figures *svc);

/*
 * Crea la risorsa figura per l'utente owner con la label label.
 *
 * Contratto (UC-07 da A02; A03, A09):
 *  - svc, label e out non devono essere NULL (GEO_ERR_INVALID_ARG);
 *  - label non vuota e di lunghezza al più GEO_FIGURE_LABEL_MAX
 *    (GEO_ERR_INVALID_ARG);
 *  - su successo assegna alla figura un id opaco stabile non zero, registra la
 *    figura come risorsa di owner e copia il record completo in out;
 *  - superato GEO_FIGURES_MAX fallisce con GEO_ERR_INVALID_ARG.
 * Lo stato di out su errore non è specificato (STANDARD-C.md §4.3).
 */
geo_status geo_figures_create(geo_figures *svc, geo_owner_id owner,
                              const char *label, geo_figure_record *out);

/*
 * Restituisce la figura registrata con l'id dato: copia il record in out e
 * restituisce GEO_OK se esiste, altrimenti GEO_ERR_INVALID_ARG (id non
 * registrato). svc e out non devono essere NULL. La lettura è il presupposto
 * delle mutazioni successive (C12/C13).
 */
geo_status geo_figures_get(const geo_figures *svc, geo_figure_id id,
                           geo_figure_record *out);

/*
 * Aggiunge una faccia orientata alla figura figure (UC-08 da A02; A03, A04,
 * A06, A09). vertex_ids è la sequenza ordinata di riferimenti a punti del
 * registro points; l'ordine definisce l'orientamento della faccia.
 *
 * Contratto:
 *  - svc, points, vertex_ids e out non devono essere NULL (GEO_ERR_INVALID_ARG);
 *  - la figura figure deve esistere nel registro (GEO_ERR_INVALID_ARG);
 *  - vertex_count da 3 a GEO_FACE_VERTEX_MAX (faccia con meno di 3 vertici
 *    degenere, A03; oltre il cap fuori MVP → GEO_ERR_INVALID_ARG);
 *  - ogni vertice deve esistere nel registro points (riferimento inesistente,
 *    UC-08 → GEO_ERR_INVALID_ARG);
 *  - nessun vertice duplicato nella stessa faccia (A03, faccia degenere →
 *    GEO_ERR_INVALID_ARG);
 *  - i primi tre vertici non devono essere collineari (A06, GEO_EPS:
 *    |u x v| <= eps|u||v| → GEO_ERR_INVALID_ARG);
 *  - ogni punto referenziato deve appartenere all'owner della figura (A09,
 *    invariante figura-punto → GEO_ERR_INVALID_ARG);
 *  - superato GEO_FACES_PER_FIGURE_MAX fallisce con GEO_ERR_INVALID_ARG;
 *  - su successo registra la faccia nella figura preservando l'ordine e ne
 *    copia il contenuto in out.
 * Lo stato di out su errore non è specificato (STANDARD-C.md §4.3).
 *
 * Fuori perimetro: il controllo che il chiamante possieda la figura è del
 * confine gRPC (F12), non del dominio. La degenerazione dei triangoli di
 * ventaglio oltre il primo e la validazione topologica della mesh sono di
 * C13/C14/C15.
 */
geo_status geo_figures_add_face(geo_figures *svc, geo_points *points,
                                geo_figure_id figure,
                                const geo_point_id *vertex_ids,
                                size_t vertex_count, geo_face *out);

/*
 * Classi topologiche di una figura (A03): esito della validazione topologica.
 * SOLID: mesh chiusa e orientata in modo coerente (cubo, tetraedro); volume e
 * area calcolabili. PLANAR_OPEN: figura piana aperta non degenere (triangolo);
 * l'area è regolare, il volume non è calcolabile per definizione (A05/A07).
 * La distinzione è per C15/C16: il percorso del volume che fallisce
 * (PLANAR_OPEN -> GEO_ERR_VOLUME_NOT_COMPUTABLE) è diverso da quello che
 * calcola (SOLID).
 */
typedef enum geo_topology_kind {
    GEO_TOPOLOGY_SOLID = 1,   /* mesh chiusa orientata: volume calcolabile */
    GEO_TOPOLOGY_PLANAR_OPEN  /* figura piana aperta non degenere: volume no */
} geo_topology_kind;

/*
 * Valida la topologia della figura (C13/C14), prerequisito dei calcoli di
 * volume (C15/C16) e area (C17/C18). La figura è una B-rep (A03): i
 * riferimenti ai vertici delle sue facce si risolvono nel registro points.
 *
 * Contratto:
 *  - svc, points e out_kind non devono essere NULL (GEO_ERR_INVALID_ARG);
 *  - la figura figure deve esistere nel registro (GEO_ERR_INVALID_ARG);
 *  - GEO_ERR_DEGENERATE se la figura è vuota (zero facce) o una faccia ha un
 *    triangolo di ventaglio di area zero (vertici coincidenti o collineari,
 *    A03/A06): add_face valida solo il primo triangolo, quindi una faccia può
 *    arrivare qui degenere sui ventaglio successivi;
 *  - GEO_ERR_TOPOLOGY se la mesh non è una superficie valida: spigolo
 *    non-manifold (condiviso da più di due facce), bordo aperto su una mesh
 *    non planare (spigolo condiviso da una sola faccia), oppure orientamento
 *    incoerente fra facce adiacenti di una mesh chiusa;
 *  - su successo restituisce GEO_OK e scrive in out_kind la classe
 *    topologica: SOLID per una mesh chiusa e coerentemente orientata,
 *    PLANAR_OPEN per una figura piana aperta non degenere (MVP: una faccia
 *    singola).
 * Lo stato di out_kind su errore non è specificato (STANDARD-C.md §4.3).
 *
 * Fuori perimetro: il calcolo di volume e area consuma questo verdetto ma
 * decide i propri errori (GEO_ERR_VOLUME_NOT_COMPUTABLE, GEO_ERR_OVERFLOW).
 */
geo_status geo_figures_validate_topology(const geo_figures *svc,
                                         const geo_points *points,
                                         geo_figure_id figure,
                                         geo_topology_kind *out_kind);

/*
 * Misura il volume di una figura (C15, coppia GREEN di C16). Solo i solidi
 * chiusi e orientati coerentemente hanno volume (A03/A05): la funzione valida
 * la topologia con geo_figures_validate_topology e calcola la somma firmata
 * dei tetraedri (un sesto del prodotto misto dei tre vertici per ogni triangolo
 * della mesh triangolata a ventaglio; valore assoluto della somma).
 *
 * Contratto (A05, A06, A07):
 *  - svc, points e out non devono essere NULL (GEO_ERR_INVALID_ARG);
 *  - la figura figure deve esistere nel registro (GEO_ERR_INVALID_ARG);
 *  - la validazione topologica esita e i suoi errori sono propagati:
 *    GEO_ERR_DEGENERATE se la figura è vuota o ha una faccia con un triangolo
 *    di ventaglio degenere (A03/A06), GEO_ERR_TOPOLOGY se la mesh non è una
 *    superficie valida (bordo aperto, spigolo non-manifold, orientamento
 *    incoerente);
 *  - GEO_ERR_VOLUME_NOT_COMPUTABLE se la figura è piana aperta (PLANAR_OPEN,
 *    nel MVP il triangolo): l'area è regolare ma il volume non ha senso
 *    (A05/A07);
 *  - GEO_ERR_OVERFLOW se il risultato al confine non è finito (A06: isfinite
 *    sul valore assoluto della somma firmata, rende visibile un overflow
 *    intermedio);
 *  - su successo scrive il volume in out e restituisce GEO_OK. L'orientamento
 *    interno coerente (normali entranti) è accettato: la somma firmata è
 *    negativa e si prende il valore assoluto (A03/A05).
 * Lo stato di out su errore non è specificato (STANDARD-C.md §4.3).
 */
geo_status geo_figures_measure_volume(const geo_figures *svc,
                                      const geo_points *points,
                                      geo_figure_id figure, double *out);

/*
 * Misura l'area della superficie di una figura (C17, coppia RED di C18).
 * L'area si calcola su ogni figura con facce non degeneri, sia chiusa (SOLID)
 * sia piana aperta (PLANAR_OPEN): somma delle aree delle facce, dove ogni
 * faccia poligonale si triangola a ventaglio dal primo vertice e l'area del
 * triangolo è metà del modulo del prodotto vettoriale dei due lati (A03/A05).
 * La funzione valida la topologia con geo_figures_validate_topology e ne
 * propaga gli errori.
 *
 * Contratto (A05, A06, A07):
 *  - svc, points e out non devono essere NULL (GEO_ERR_INVALID_ARG);
 *  - la figura figure deve esistere nel registro (GEO_ERR_INVALID_ARG);
 *  - la validazione topologica esita e i suoi errori sono propagati:
 *    GEO_ERR_DEGENERATE se la figura è vuota o ha una faccia con un triangolo
 *    di ventaglio degenere (A03/A06), GEO_ERR_TOPOLOGY se la mesh non è una
 *    superficie valida (bordo aperto, spigolo non-manifold, orientamento
 *    incoerente);
 *  - GEO_ERR_OVERFLOW se il risultato al confine non è finito (A06: isfinite
 *    sulla somma delle aree, rende visibile un overflow intermedio);
 *  - su successo scrive l'area in out e restituisce GEO_OK. La figura piana
 *    aperta (PLANAR_OPEN, nel MVP il triangolo) ha area regolare: l'area è
 *    calcolabile anche dove il volume non lo è (A05/A07).
 * Lo stato di out su errore non è specificato (STANDARD-C.md §4.3).
 */
geo_status geo_figures_measure_area(const geo_figures *svc,
                                    const geo_points *points,
                                    geo_figure_id figure, double *out);

/*
 * Assegna il colore di figura (UC-14 da A02; A08). Il colore è il default per
 * tutte le facce della figura che non hanno un override proprio.
 *
 * Contratto:
 *  - svc non deve essere NULL (GEO_ERR_INVALID_ARG);
 *  - la figura figure deve esistere nel registro (GEO_ERR_NOT_FOUND, A07:
 *    mutazione per id);
 *  - color è sempre valido: i canali sono uint8_t, il range [0,255] è garantito
 *    per costruzione; la validazione dei uint32 del protobuf è dell'adapter
 *    (E07), non del dominio;
 *  - su successo registra il colore sul record della figura (has_color true).
 * Fuori perimetro: il controllo che il chiamante possieda la figura è del
 * confine gRPC (F12), non del dominio.
 */
geo_status geo_figures_set_color(geo_figures *svc, geo_figure_id figure,
                                 geo_color color);

/*
 * Assegna il colore di faccia come override (UC-15 da A02; A08). Il colore
 * della faccia prevale sul colore di figura quando presente. L'override è
 * legato all'indice della faccia nell'array della figura: il dominio non ha un
 * id di faccia (A08, debito dichiarato).
 *
 * Contratto:
 *  - svc non deve essere NULL (GEO_ERR_INVALID_ARG);
 *  - la figura figure deve esistere nel registro (GEO_ERR_NOT_FOUND, A07);
 *  - face_index deve riferire una faccia esistente (face_index < face_count),
 *    altrimenti GEO_ERR_NOT_FOUND (A08: faccia inesistente);
 *  - su successo registra il colore sulla faccia (has_color true).
 * Fuori perimetro: il controllo che il chiamante possieda la figura è del
 * confine gRPC (F12), non del dominio.
 */
geo_status geo_figures_set_face_color(geo_figures *svc, geo_figure_id figure,
                                      size_t face_index, geo_color color);

#endif /* GEO_FIGURES_H */
