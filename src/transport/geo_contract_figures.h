#ifndef GEO_CONTRACT_FIGURES_H
#define GEO_CONTRACT_FIGURES_H

#include "geo_common.h"  /* geo_status: catalogo errori di dominio (A07) */
#include "geo_figures.h" /* geo_figures, geo_figure_record, cap figure (C10/C12) */
#include "geo_points.h"  /* geo_points: registro punti per i riferimenti (C12) */

/*
 * Mirror C dei messaggi figure di figures.proto (package geometry.v1): Face,
 * Figure e il Color di common.proto. È la forma in cui lo schema figure è
 * testabile senza protoc (non ancora installato: installazione a B11,
 * generazione a E14): i message field (FigureId, Color) diventano i flag
 * has_* più il valore, la string label proto3 diventa un puntatore const
 * ("" = campo assente, che in proto3 collassa sulla stringa vuota), i repeated
 * PointId/vertex_ids e repeated Face/faces diventano array a cap fisso con
 * count.
 *
 * Header definitivo dell'adapter (E05), migrato da test/unit/geo_contract_figures.h
 * dove era scaffolding di test (la collocazione in src/ era decisione di E05):
 * qui vive l'adapter schema -> dominio che la suite contract_figures consuma. Lo
 * stub test/unit/stub_contract_figures.c resta su disco come scaffolding di test,
 * fuori dal build (pattern D02/D03, come contract_coords/stub_contract_coords.c).
 *
 * Semantica del "mancante" (deciso in E04, coerente con E02):
 *  - FigureId e Color sono message field: in proto3 hanno presenza nativa.
 *    has_id == 0 (figura senza il campo figure_id) è un rifiuto: una Figure
 *    deve portare il suo id (A04); l'id autoritativo resta però quello che il
 *    server assegna alla creazione (A04), il valore nel messaggio è opaco e
 *    non vincolante. has_color == 0 è invece lo stato valido "colore non
 *    assegnato" (A08): assente, non un valore convenzionale.
 *  - la label è una string proto3 senza presenza: il campo assente collassa su
 *    "" (vuota). La label vuota o oltre GEO_FIGURE_LABEL_MAX è un rifiuto
 *    (UC-07, A02).
 *  - i canali del colore sono uint32 nel protobuf (protobuf non ha uint8); la
 *    validazione [0,255] vive al confine dell'adapter (A08): il dominio è
 *    uint8_t e non la conosce.
 */

typedef struct geo_contract_color {
    uint32_t r; /* canale rosso, 0..255; fuori range = INVALID_ARGUMENT (A08) */
    uint32_t g;
    uint32_t b;
} geo_contract_color;

/*
 * Mirror C di Face (figures.proto): sequenza ordinata di riferimenti a punti
 * (A03); l'ordine dei vertici definisce l'orientamento. vertex_count da 3 a
 * GEO_FACE_VERTEX_MAX (triangoli e quads del catalogo A03); fuori dal cap la
 * faccia è degenere o fuori MVP. has_color/color: override di faccia (UC-15,
 * A08), assente = nessun override.
 */
typedef struct geo_contract_face {
    size_t vertex_count;                          /* vertici effettivi, 3..GEO_FACE_VERTEX_MAX */
    uint64_t vertex_ids[GEO_FACE_VERTEX_MAX];     /* id punto, risolti nel registro points */
    int has_color;                                /* override di faccia presente (A08) */
    geo_contract_color color;
} geo_contract_face;

/*
 * Mirror C di Figure (figures.proto): id opaco, label, facce e colore di
 * figura. face_count da 0 a GEO_FACES_PER_FIGURE_MAX (le facce si aggiungono
 * una alla volta, UC-08; oltre il cap è fuori MVP). Alla creazione la figura è
 * vuota; le facce arrivano con AddFace (UC-08).
 */
typedef struct geo_contract_figure {
    int has_id;                                   /* FigureId presente sul filo */
    uint64_t figure_id;                           /* valore opaco, non vincolante (A04) */
    const char *label;                            /* string proto3; "" = vuota/assente */
    size_t face_count;
    geo_contract_face faces[GEO_FACES_PER_FIGURE_MAX];
    int has_color;                                /* colore di figura presente (A08) */
    geo_contract_color color;
} geo_contract_figure;

/*
 * Adapter contratto -> dominio (E05, coppia GREEN di E04). Valida lo schema
 * figure al confine e lo materializza nel servizio figure: crea la figura con
 * la label (UC-07), aggiunge le facce con i vertex_ids (UC-08) e assegna i
 * colori di figura e faccia (UC-14/15), coerente con geo_figures_create (C10),
 * geo_figures_add_face (C12) e geo_figures_set_color/set_face_color (C20).
 *
 * Contratto:
 *  - fig, svc, points o out NULL -> GEO_ERR_INVALID_ARG;
 *  - has_id == 0 (figura senza id) -> GEO_ERR_INVALID_ARG (A04: una Figure
 *    deve portare il suo figure_id; l'id autoritativo resta quello assegnato
 *    dal server alla creazione);
 *  - label vuota, NULL o oltre GEO_FIGURE_LABEL_MAX -> GEO_ERR_INVALID_ARG
 *    (UC-07, A02; la validazione è delegata a geo_figures_create);
 *  - colori (di figura o di faccia) con un canale fuori [0,255] ->
 *    GEO_ERR_INVALID_ARG (A08: la validazione dei uint32 del protobuf è del
 *    confine, il dominio è uint8_t);
 *  - face_count oltre GEO_FACES_PER_FIGURE_MAX, oppure una faccia con
 *    vertex_count fuori [3, GEO_FACE_VERTEX_MAX] -> GEO_ERR_INVALID_ARG
 *    (faccia degenere o fuori MVP, A03);
 *  - i riferimenti ai vertici (esistenza nel registro points, vertici duplicati,
 *    collinearità del primo triangolo di ventaglio, ownership) sono delegati a
 *    geo_figures_add_face (C12), che li rifiuta con GEO_ERR_INVALID_ARG
 *    (UC-08, A03/A06/A09);
 *  - su successo restituisce GEO_OK e copia in out il record finale della
 *    figura materializzata (id assegnato, label, owner, facce nell'ordine,
 *    colori).
 *  Lo stato di out su errore non è specificato (STANDARD-C.md §4.3).
 *
 * Ordine di materializzazione: prima la creazione (label), poi le facce
 * nell'ordine, poi i colori. Un errore su una faccia lascia la figura già
 * creata nel registro: l'atomicità delle mutazioni del ramo figure è fuori
 * perimetro del dominio (a thread singolo, STANDARD-C.md §1; il rollback è del
 * ramo D). I test di rifiuto di E04 su riferimenti/degenerazioni usano figure
 * a una faccia sola, così l'esito è deterministico e il contratto resta
 * indipendente dall'ordine dei controlli che E05 sceglie.
 *
 * Fuori perimetro: il controllo che il chiamante possieda la figura è del
 * confine gRPC (F12), non del dominio.
 */
geo_status geo_contract_figure_apply(const geo_contract_figure *fig,
                                     geo_figures *svc,
                                     geo_points *points,
                                     geo_owner_id owner,
                                     geo_figure_record *out);

#endif /* GEO_CONTRACT_FIGURES_H */
