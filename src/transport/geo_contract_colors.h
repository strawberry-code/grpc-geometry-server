#ifndef GEO_CONTRACT_COLORS_H
#define GEO_CONTRACT_COLORS_H

#include "geo_contract_figures.h" /* geo_contract_color (mirror C di Color, common.proto),
                                   * geo_figures, geo_figure_id, geo_figure_record (C10/C12) */

/*
 * Adapter contratto -> dominio per i colori (E07, coppia GREEN di E06).
 *
 * Il mirror del messaggio Color (common.proto, package geometry.v1) è
 * geo_contract_color, definito in geo_contract_figures.h: è lo stesso messaggio
 * che le figure incorporano (Figure.color, Face.color), quindi la suite colori
 * lo riusa invece di duplicarlo. I canali sono uint32 perché protobuf non ha
 * uint8 (A08); la validazione [0,255] vive qui, al confine dell'adapter, e il
 * dominio (geo_color, uint8_t) non la conosce (C20): nel dominio il range è
 * garantito per costruzione.
 *
 * Header definitivo dell'adapter (E07), migrato da test/unit/geo_contract_colors.h
 * dove era scaffolding di test (la collocazione in src/ è la stessa decisione
 * di E03/E05 per coords e figure): qui vive l'adapter schema -> dominio che la
 * suite contract_colors consuma. Lo stub test/unit/stub_contract_colors.c resta
 * su disco come scaffolding di test, fuori dal build (pattern D02/D03).
 *
 * Semantica del "mancante" (A08, coerente con E02/E04):
 *  - Color è un message field: in proto3 ha presenza nativa. Un colore assente
 *    (has_color false nel record) è "nessun colore", distinto da un colore
 *    presente anche se nero (0,0,0).
 *  - i singoli canali sono uint32 scalari senza presenza: un canale omesso
 *    collassa su 0 (regola proto3). 0 è un canale valido: un Color {0,0,0} è il
 *    nero assegnato, non un errore di schema.
 *
 * Contratto comune ai due adapter:
 *  - color NULL o svc NULL -> GEO_ERR_INVALID_ARG;
 *  - un canale fuori [0,255] -> GEO_ERR_INVALID_ARG (A08): la validazione
 *    avviene prima della delega al dominio, quindi nessuna mutazione sul
 *    registro in caso di rifiuto;
 *  - su colori validi la delega è a geo_figures_set_color (UC-14) e
 *    geo_figures_set_face_color (UC-15), che gestiscono i rifiuti di dominio:
 *    figura inesistente -> GEO_ERR_NOT_FOUND (A07), faccia inesistente ->
 *    GEO_ERR_NOT_FOUND (A08);
 *  - su successo il colore è registrato sul record (figura o faccia) e si
 *    rilegge con geo_figures_get: has_color true e canali copiati nel
 *    geo_color.
 *
 * La precedenza eff(fig,f) = f.has_color ? f.color : (fig.has_color ? fig.color
 * : assente) (A08) non è una funzione dell'adapter: è la semantica del record
 * dopo l'applicazione dei due colori. La suite E06 la verifica sui dati
 * persistiti, con la stessa regola che C19 applica al dominio. Fuori perimetro:
 * il controllo di ownership della figura è del confine gRPC (F12), non del
 * dominio né di questi adapter.
 */
geo_status geo_contract_set_figure_color(const geo_contract_color *color,
                                         geo_figures *svc,
                                         geo_figure_id figure);

geo_status geo_contract_set_face_color(const geo_contract_color *color,
                                       geo_figures *svc,
                                       geo_figure_id figure,
                                       uint32_t face_index);

#endif /* GEO_CONTRACT_COLORS_H */
