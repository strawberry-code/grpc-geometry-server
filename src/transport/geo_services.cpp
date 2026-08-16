/*
 * geo_services.cpp — scheletro degli handler dei servizi gRPC (E10).
 *
 * Implementa la parte della superficie di geo_services.h che il dominio C
 * sostiene: point_create, point_delete, point_move, figure_create,
 * figure_add_face, figure_set_color, figure_set_face_color. È la verifica
 * eseguibile del wiring contratto -> dominio, senza dipendere dal codegen
 * protobuf (E14).
 *
 * compute_area/compute_volume (C15/C18) implementano qui il wiring geometrico
 * (F14): delega a geo_figures_measure_area/volume, che compongono la
 * validazione topologica (geo_figures_validate_topology, C14) e il calcolo,
 * propagandone i codici (DEGENERATE/TOPOLOGY, e VOLUME_NOT_COMPUTABLE/OVERFLOW
 * per volume/area, A05/A06/A07). L'ownership è già verificata da F12 prima
 * dell'handler (A09): qui non si duplica. auth_register è
 * definito qui da F06 come delega a geo_auth_register (flusso C di account
 * creation, F05/F06). point_move è definito qui da E14 (wiring del gap C05/C06:
 * il dominio geo_points_move è arrivato con C06, la superficie di servizio
 * restava non cablata). auth_login è implementato qui da F08 (token e PBKDF2
 * sono arrivati con F04/F07). Finchè un handler dichiarato non è definito, un
 * link che lo chiami fallisce: è la salvaguardia che impedisce di chiamare una
 * superficie il cui dominio non è ancora pronto. I nodi a valle che li
 * implementano aggiungono la definizione qui dentro.
 *
 * La tabella di mapping geo_status -> status gRPC è di E11/E12 (qui gli handler
 * tornano geo_status, nessun tipo gRPC); la conversione protobuf <-> mirror C /
 * record di dominio è dell'adapter gRPC di B07/E14. L'ownership delle RPC per id
 * è verificata da F12 prima di questi handler (A09): qui non si duplica.
 */

#include "geo_services.h"

#include <time.h> /* time(NULL): orologio del TTL token (A10, F08) */

namespace geo {
namespace svc {

geo_status auth_register(service_context &ctx,
                         const geo_contract_register_request &req,
                         geo_owner_id &out_user_id)
{
    /* RPC Auth.Register (UC-01, anonima). Delega al flusso C di account creation
     * (F06): geo_auth_register valida lo schema (geo_auth_validate_username +
     * password [8,128] byte), verifica l'univocità dello username (duplicato ->
     * GEO_ERR_CONFLICT, ALREADY_EXISTS al filo via E12), assegna l'id opaco,
     * deriva PBKDF2 (F04) e persiste il record. Il count delle iterazioni è il
     * default di produzione (GEO_AUTH_ITERATIONS_DEFAULT, OWASP 2023); i test
     * passano un count basso direttamente a geo_auth_register (A14), senza
     * passare da qui. ctx.store NULL è un errore di programmazione:
     * geo_auth_register risponde INVALID_ARG. */
    return geo_auth_register(ctx.store, req.username, req.password,
                             req.password_len, GEO_AUTH_ITERATIONS_DEFAULT,
                             &out_user_id);
}

geo_status auth_login(service_context &ctx,
                      const geo_contract_login_request &req,
                      char *out_token)
{
    geo_store_user user;
    geo_status st;

    /* Validazione delle credenziali al confine (E09/F08): geo_contract_login
     * valida lo schema e verifica la password con la PBKDF2 di F04, con esito
     * uniforme per password errata e username inesistente (anti-enumerazione
     * A10; dentro c'è anche la PBKDF2 fittizia per la parità di tempo). Il
     * fallimento non rivela quale dei due casi è: NOT_FOUND, UNAUTHENTICATED
     * al filo (E12). */
    st = geo_contract_login(&req, ctx.store);
    if (st != GEO_OK) {
        return st;
    }

    /* Risoluzione dell'id opaco (A09): l'ownership è chiavata sull'id, mai sullo
     * username. Il find è già avvenuto dentro geo_contract_login; qui si ripete
     * perché l'adapter non espone il record trovato. */
    st = geo_store_user_find_by_username(ctx.store, req.username, &user);
    if (st != GEO_OK) {
        return st;
    }

    /* Emissione del token opaco (A10, F08): 32 byte casuali hex 64, TTL 24h,
     * store in memoria. ctx.sessions NULL è un errore di programmazione (il
     * server non lo ha creato): geo_session_issue risponde INVALID_ARG. */
    return geo_session_issue(ctx.sessions, user.id, time(NULL),
                             out_token, GEO_SVC_TOKEN_BUF_LEN);
}

geo_status point_create(service_context &ctx,
                        const geo_contract_coords &coords,
                        geo_owner_id owner,
                        geo_point_record &out)
{
    geo_point p;
    geo_status st;

    /* Validazione al confine (E03): coordinate finite (A06) e messaggio
     * presente (present, E02). L'adapter produce il geo_point value object. */
    st = geo_contract_coords_to_point(&coords, &p);
    if (st != GEO_OK) {
        return st;
    }
    /* Creazione della risorsa (C04): assegna l'id, scrive owner, registra.
     * ctx.points NULL -> GEO_ERR_INVALID_ARG nel servizio (validazione al
     * confine del dominio). */
    return geo_points_create(ctx.points, owner, p.x, p.y, p.z, &out);
}

geo_status point_delete(service_context &ctx, geo_point_id id)
{
    /* Rimozione protetta (C08, A04): un punto referenziato da una faccia è
     * rifiutato senza effetti collaterali. L'ownership del punto è già stata
     * verificata da F12. */
    return geo_points_delete(ctx.points, ctx.figures, id);
}

geo_status point_move(service_context &ctx,
                      geo_point_id id,
                      const geo_contract_coords &coords,
                      geo_point_record &out)
{
    geo_point p;
    geo_point_record rec;
    geo_status st;

    /* Risoluzione per id prima della validazione di dominio (ordine
     * anti-enumerazione A09/M4.3). F12 ha già verificato ownership prima di
     * questo handler (il punto esiste e appartiene al chiamante): l'owner del
     * record è il principal da passare a geo_points_move, che al livello di
     * dominio ricontrolla ownership su una risorsa già autorizzata. */
    st = geo_points_get(ctx.points, id, &rec);
    if (st != GEO_OK) {
        return st;
    }

    /* Validazione delle nuove coordinate al confine (E03): finite (A06) e
     * messaggio presente (present, E02). L'adapter produce il geo_point value
     * object. */
    st = geo_contract_coords_to_point(&coords, &p);
    if (st != GEO_OK) {
        return st;
    }

    /* Spostamento in place (C06, A04): id e owner preservati, nessuna
     * riconvalida topologica delle figure referenzianti (la degenerazione emerge
     * al calcolo). */
    st = geo_points_move(ctx.points, rec.owner, id, p.x, p.y, p.z);
    if (st != GEO_OK) {
        return st;
    }

    /* Risposta: lo stato corrente con le nuove coordinate (A02: lo stato si
     * legge dalle risposte delle mutazioni). */
    return geo_points_get(ctx.points, id, &out);
}

geo_status figure_create(service_context &ctx,
                         const char *label,
                         geo_owner_id owner,
                         geo_figure_record &out)
{
    /* Creazione della risorsa (C10): valida la label (non vuota, <=
     * GEO_FIGURE_LABEL_MAX), assegna l'id, scrive owner, figura vuota. */
    return geo_figures_create(ctx.figures, owner, label, &out);
}

geo_status figure_add_face(service_context &ctx,
                           geo_figure_id figure,
                           const geo_contract_face &face,
                           geo_figure_record &out)
{
    geo_point_id verts[GEO_FACE_VERTEX_MAX];
    geo_face face_out;
    geo_figure_record rec;
    size_t new_face_index;
    size_t i;
    geo_status st;

    /* Lettura corrente della figura (C10): serve a sapere quale indice avrà la
     * faccia appena aggiunta (per l'eventuale override di colore). L'ownership
     * della figura è già stata verificata da F12 prima di questo handler. */
    st = geo_figures_get(ctx.figures, figure, &rec);
    if (st != GEO_OK) {
        return st;
    }
    new_face_index = rec.face_count;

    /* Traduzione dei vertex_ids del mirror (uint64_t) nei geo_point_id del
     * dominio (C12). vertex_count fuori [3, GEO_FACE_VERTEX_MAX], riferimenti
     * inesistenti, duplicati e collinearità sono gestiti da geo_figures_add_face. */
    if (face.vertex_count > GEO_FACE_VERTEX_MAX) {
        return GEO_ERR_INVALID_ARG; /* cap del mirror: mai oltre il buffer (C11) */
    }
    /* Schema al confine (A08): un override di colore fuori [0,255] rifiuta la
     * richiesta PRIMA di aggiungere la faccia, così il registro resta intatto
     * (stessa disciplina della pre-validazione di E05 su figure_apply). La
     * validazione canonica del range vive in geo_contract_colors.c (E07); qui
     * è ripetuta perché applicare il colore dopo l'aggiunta (come fa il ramo
     * sotto) non garantirebbe l'atomicità del rifiuto. Il post-check in
     * geo_contract_set_face_color resta: è l'applicazione vera e propria. */
    if (face.has_color &&
        (face.color.r > 255u || face.color.g > 255u || face.color.b > 255u)) {
        return GEO_ERR_INVALID_ARG;
    }
    for (i = 0; i < face.vertex_count; ++i) {
        verts[i].value = face.vertex_ids[i];
    }
    st = geo_figures_add_face(ctx.figures, ctx.points, figure, verts,
                              face.vertex_count, &face_out);
    if (st != GEO_OK) {
        return st;
    }

    /* Override di colore della faccia (proto Face.color, UC-15/A08): il dominio
     * aggiunge la faccia senza colore (C12); se il mirror la porta, lo si
     * applica sull'indice appena creato via l'adapter colori (E07). */
    if (face.has_color) {
        st = geo_contract_set_face_color(&face.color, ctx.figures, figure,
                                         (uint32_t)new_face_index);
        if (st != GEO_OK) {
            return st;
        }
    }

    /* Risposta: lo stato corrente della figura (A02: lo stato si legge dalle
     * risposte delle mutazioni). */
    return geo_figures_get(ctx.figures, figure, &out);
}

geo_status figure_set_color(service_context &ctx,
                            geo_figure_id figure,
                            const geo_contract_color &color,
                            geo_figure_record &out)
{
    geo_status st;

    /* Validazione canali [0,255] al confine e delega (E07/C20). Figura
     * inesistente: GEO_ERR_NOT_FOUND. */
    st = geo_contract_set_figure_color(&color, ctx.figures, figure);
    if (st != GEO_OK) {
        return st;
    }
    return geo_figures_get(ctx.figures, figure, &out);
}

geo_status figure_set_face_color(service_context &ctx,
                                 geo_figure_id figure,
                                 uint32_t face_index,
                                 const geo_contract_color &color,
                                 geo_figure_record &out)
{
    geo_status st;

    /* Validazione canali [0,255] al confine e delega (E07/C20). Faccia
     * inesistente: GEO_ERR_NOT_FOUND. */
    st = geo_contract_set_face_color(&color, ctx.figures, figure, face_index);
    if (st != GEO_OK) {
        return st;
    }
    return geo_figures_get(ctx.figures, figure, &out);
}

geo_status compute_area(service_context &ctx,
                        geo_figure_id figure,
                        double &out_area)
{
    /* Wiring geometrico (F14): delega al calcolo di dominio C18. La figura è
     * risolta per id dentro geo_figures_measure_area, che compone la
     * validazione topologica (C14: DEGENERATE/TOPOLOGY propagati) e la somma
     * delle aree delle facce (A05), con OVERFLOW al confine se il risultato non
     * è finito (A06). L'ownership è già verificata da F12 prima di questo
     * handler (A09): qui non si duplica. */
    return geo_figures_measure_area(ctx.figures, ctx.points, figure, &out_area);
}

geo_status compute_volume(service_context &ctx,
                          geo_figure_id figure,
                          double &out_volume)
{
    /* Wiring geometrico (F14): delega al calcolo di dominio C16. La figura è
     * risolta per id dentro geo_figures_measure_volume, che compone la
     * validazione topologica (C14: DEGENERATE/TOPOLOGY propagati), rifiuta le
     * figure piane aperte (PLANAR_OPEN -> GEO_ERR_VOLUME_NOT_COMPUTABLE,
     * A05/A07) e segnala OVERFLOW al confine se il risultato non è finito
     * (A06). L'ownership è già verificata da F12 prima di questo handler
     * (A09): qui non si duplica. */
    return geo_figures_measure_volume(ctx.figures, ctx.points, figure,
                                      &out_volume);
}

} /* namespace svc */
} /* namespace geo */
