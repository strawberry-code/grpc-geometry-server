/*
 * geo_services_grpc.cpp — adapter gRPC dei servizi (E14).
 *
 * Implementa le classi dichiarate in geo_services_grpc.h: le implementazioni
 * concrete delle classi Service generate dal codegen protobuf, che incapsulano
 * gli handler di geo_services.h (E10) con le guardie di confine F10/F12.
 *
 * Il flusso di ogni RPC protetta è quello fisso anti-enumerazione di
 * A09/M4.3: estrazione del bearer dai metadata -> guardia di autenticazione
 * F10 (su rifiuto UNAUTHENTICATED, nessun handler invocato) -> per le RPC
 * per-id, guardia di ownership F12 (su rifiuto NOT_FOUND uniforme, nessun
 * handler invocato) -> traduzione protobuf -> mirror C / record di dominio ->
 * handler -> mapping geo_status -> grpc::StatusCode (tabella E12, cast
 * numerico del mirror geo_grpc_status) con messaggio sicuro.
 *
 * Le uniche eccezioni alla tabella E12 sono i due status del layer auth
 * (E10/A10): ALREADY_EXISTS per la registrazione duplicata (geo_status
 * GEO_ERR_CONFLICT, che E12 mappa su ABORTED) e UNAUTHENTICATED per il login
 * fallito (geo_status GEO_ERR_NOT_FOUND, che E12 mappa su NOT_FOUND). Sono la
 * "seconda tabella del confine auth" che E11/E12 hanno dichiarato di lasciare
 * a chi modella il confine (E14): qui vivono, documentate, senza toccare la
 * tabella di dominio.
 */

#include "geo_services_grpc.h"

extern "C" {
#include "geo_auth_guard.h"      /* geo_auth_check_context, geo_auth_scope (F10) */
#include "geo_contract_status.h" /* geo_contract_status_to_grpc, geo_grpc_status (E12) */
#include "geo_owner_guard.h"     /* geo_owner_guard_point/figure (F12) */
}

#include <grpcpp/grpcpp.h>

#include <cstddef> /* size_t */
#include <cstring> /* strncmp */
#include <ctime>   /* time */

namespace geo {
namespace svc {

namespace {

/* Cap del buffer del messaggio sicuro della tabella E12: i messaggi sono
 * stringhe fisse brevi, 128 byte è un margine ampio e privo di allocazioni. */
constexpr size_t kStatusMsgCap = 128;

/* Messaggio sicuro per i rifiuti di autenticazione (A10, UC-19): fisso,
 * generico, senza dettagli (non rivela se lo username esiste). */
constexpr char kUnauthenticatedMsg[] = "credenziali non valide";

/* Messaggio sicuro per la registrazione duplicata (A10/F06): ALREADY_EXISTS,
 * specifico alla registrazione, limite dichiarato dell'anti-enumerazione. */
constexpr char kAlreadyExistsMsg[] = "username già registrato";

/*
 * Estrae il valore dell'header `authorization` dai metadata della chiamata.
 * gRPC/HTTP2 normalizza le chiavi dei metadata in minuscolo, quindi
 * "authorization" è la forma canonica lato server (lato client, l'harness
 * inietta "authorization" con SetBearerToken). Assente -> stringa vuota, che
 * la guardia F10 tratta come token non presentato. Il confronto è esplicito
 * sui byte (strncmp) per non dipendere da operator== di grpc::string_ref.
 */
std::string GetAuthHeader(grpc::ServerContext *ctx)
{
    constexpr const char kAuthKey[] = "authorization";
    constexpr size_t kAuthKeyLen = sizeof(kAuthKey) - 1;
    for (const auto &kv : ctx->client_metadata()) {
        if (kv.first.length() == kAuthKeyLen &&
            std::strncmp(kv.first.data(), kAuthKey, kAuthKeyLen) == 0) {
            return std::string(kv.second.data(), kv.second.length());
        }
    }
    return "";
}

/* Mappa un geo_status sullo status gRPC del canone (tabella E12) con il
 * messaggio sicuro di geo_contract_status_to_grpc. Il mirror geo_grpc_status
 * ha i valori numerici di google/rpc/code.proto (verificato da E11): il cast è
 * numerico e senza ambiguità. */
grpc::Status ToGrpcStatus(geo_status st)
{
    char msg[kStatusMsgCap];
    const geo_grpc_status gs = geo_contract_status_to_grpc(st, msg, sizeof(msg));
    return grpc::Status(static_cast<grpc::StatusCode>(gs), msg);
}

/* UNAUTHENTICATED al filo per i rifiuti della guardia F10: la guardia torna
 * GEO_ERR_NOT_FOUND uniforme (A10, M3.2/O3.1), ma il confine del layer auth la
 * traduce in UNAUTHENTICATED, uno status che il dominio non conosce (A07). */
grpc::Status Unauthenticated()
{
    return grpc::Status(grpc::StatusCode::UNAUTHENTICATED, kUnauthenticatedMsg);
}

/*
 * Guardia di autenticazione F10 per le RPC protette: estrae il bearer dai
 * metadata, valida contro lo store sessioni e risolve l'id canonico. Su esito
 * diverso da GEO_OK la RPC deve rispondere UNAUTHENTICATED senza eseguire
 * l'handler (fail-secure, invariante X3 di A15). Il chiamante decide il messaggio:
 * qui si restituisce lo status della guardia, il mapping al filo è del metodo.
 */
geo_status Authorize(service_context &ctx, grpc::ServerContext *gctx,
                     geo_owner_id &owner)
{
    const std::string header = GetAuthHeader(gctx);
    return geo_auth_check_context(ctx.sessions, GEO_AUTH_SCOPE_PROTECTED,
                                  header.c_str(), time(nullptr), &owner);
}

/* Copia il record di dominio del punto nel messaggio Point del wire, senza
 * owner (A09: l'owner non viaggia sul filo). */
void FillPoint(geometry::v1::Point *out, const geo_point_record &rec)
{
    out->mutable_point_id()->set_value(rec.id.value);
    out->mutable_coords()->set_x(rec.coords.x);
    out->mutable_coords()->set_y(rec.coords.y);
    out->mutable_coords()->set_z(rec.coords.z);
}

/* Copia il record di dominio della figura nel messaggio Figure del wire:
 * id, label, facce orientate e colori (figura e override di faccia). La
 * presenza del colore segue A08: campo messaggio assente = nessun colore. */
void FillFigure(geometry::v1::Figure *out, const geo_figure_record &rec)
{
    out->mutable_figure_id()->set_value(rec.id.value);
    out->set_label(rec.label);
    for (size_t i = 0; i < rec.face_count; ++i) {
        geometry::v1::Face *face = out->add_faces();
        for (size_t j = 0; j < rec.faces[i].vertex_count; ++j) {
            face->add_vertex_ids()->set_value(rec.faces[i].vertex_ids[j].value);
        }
        if (rec.faces[i].has_color) {
            face->mutable_color()->set_r(rec.faces[i].color.r);
            face->mutable_color()->set_g(rec.faces[i].color.g);
            face->mutable_color()->set_b(rec.faces[i].color.b);
        }
    }
    if (rec.has_color) {
        out->mutable_color()->set_r(rec.color.r);
        out->mutable_color()->set_g(rec.color.g);
        out->mutable_color()->set_b(rec.color.b);
    }
}

} /* namespace */

/* --------------------------------------------------------------- Auth */

grpc::Status AuthService::Register(grpc::ServerContext *context,
                                   const geometry::v1::RegisterRequest *request,
                                   geometry::v1::RegisterResponse *response)
{
    (void)context; /* Register è anonima (A10): nessuna guardia, nessun id dal contesto. */

    /* Traduzione RegisterRequest -> mirror C (E09): username string proto3
     * (c_str() mai NULL: assente collassa su ""), password bytes proto3 con
     * lunghezza in byte. La validazione dello schema è di geo_auth_register
     * (F06): qui il wire non la ripete. */
    geo_contract_register_request req;
    req.username = request->username().c_str();
    req.password = reinterpret_cast<const unsigned char *>(request->password().data());
    req.password_len = request->password().size();

    geo_owner_id user_id;
    const geo_status st = auth_register(ctx_, req, user_id);
    if (st == GEO_ERR_CONFLICT) {
        /* Registrazione duplicata (A10/F06): ALREADY_EXISTS al filo, la
         * "seconda tabella" del layer auth (la tabella di dominio E12 mappa
         * CONFLICT su ABORTED, ma qui il conflitto è di credenziali, non di
         * modifica). Messaggio sicuro, specifico alla registrazione. */
        return grpc::Status(grpc::StatusCode::ALREADY_EXISTS, kAlreadyExistsMsg);
    }
    if (st != GEO_OK) {
        return ToGrpcStatus(st);
    }

    /* RegisterResponse porta solo l'id opaco (A10: nessun token alla
     * registrazione). */
    response->mutable_user_id()->set_value(user_id.value);
    return grpc::Status::OK;
}

grpc::Status AuthService::Login(grpc::ServerContext *context,
                                const geometry::v1::LoginRequest *request,
                                geometry::v1::LoginResponse *response)
{
    (void)context; /* Login è anonima (A10): nessuna guardia. */

    geo_contract_login_request req;
    req.username = request->username().c_str();
    req.password = reinterpret_cast<const unsigned char *>(request->password().data());
    req.password_len = request->password().size();

    char token[GEO_SVC_TOKEN_BUF_LEN];
    const geo_status st = auth_login(ctx_, req, token);
    if (st == GEO_ERR_NOT_FOUND) {
        /* Credenziali non valide, uniforme per password errata e username
         * inesistente (anti-enumerazione A10/M2.3): UNAUTHENTICATED al filo. */
        return Unauthenticated();
    }
    if (st != GEO_OK) {
        return ToGrpcStatus(st);
    }

    response->set_token(token);
    return grpc::Status::OK;
}

/* -------------------------------------------------------------- Points */

grpc::Status PointsService::CreatePoint(grpc::ServerContext *context,
                                        const geometry::v1::CreatePointRequest *request,
                                        geometry::v1::CreatePointResponse *response)
{
    geo_owner_id owner;
    if (const geo_status st = Authorize(ctx_, context, owner); st != GEO_OK) {
        return Unauthenticated();
    }

    /* CreatePointRequest.coords è un message field (E02): present == 0 segnala
     * l'assenza sul filo, che l'adapter E03 rifiuta. Le coordinate assenti
     * leggono il default proto3 (0.0) e vengono ignorate dal rifiuto. */
    geo_contract_coords coords;
    coords.present = request->has_coords() ? 1 : 0;
    coords.x = request->coords().x();
    coords.y = request->coords().y();
    coords.z = request->coords().z();

    geo_point_record rec;
    const geo_status st = point_create(ctx_, coords, owner, rec);
    if (st != GEO_OK) {
        return ToGrpcStatus(st);
    }
    FillPoint(response->mutable_point(), rec);
    return grpc::Status::OK;
}

grpc::Status PointsService::MovePoint(grpc::ServerContext *context,
                                      const geometry::v1::MovePointRequest *request,
                                      geometry::v1::MovePointResponse *response)
{
    geo_owner_id owner;
    if (const geo_status st = Authorize(ctx_, context, owner); st != GEO_OK) {
        return Unauthenticated();
    }

    geo_point_id id;
    id.value = request->point_id().value();

    /* Ownership F12 PRIMA dell'handler (A09): punto altrui e id inesistente
     * collassano su NOT_FOUND uniforme; l'handler non viene invocato su rifiuto
     * (invariante X3 di A15). */
    if (const geo_status st = geo_owner_guard_point(ctx_.points, id, owner);
        st != GEO_OK) {
        return ToGrpcStatus(st);
    }

    geo_contract_coords coords;
    coords.present = request->has_coords() ? 1 : 0;
    coords.x = request->coords().x();
    coords.y = request->coords().y();
    coords.z = request->coords().z();

    geo_point_record rec;
    const geo_status st = point_move(ctx_, id, coords, rec);
    if (st != GEO_OK) {
        return ToGrpcStatus(st);
    }
    FillPoint(response->mutable_point(), rec);
    return grpc::Status::OK;
}

grpc::Status PointsService::DeletePoint(grpc::ServerContext *context,
                                        const geometry::v1::DeletePointRequest *request,
                                        geometry::v1::DeletePointResponse *response)
{
    (void)response; /* DeletePointResponse{} è un messaggio vuoto del package (E13). */

    geo_owner_id owner;
    if (const geo_status st = Authorize(ctx_, context, owner); st != GEO_OK) {
        return Unauthenticated();
    }

    geo_point_id id;
    id.value = request->point_id().value();

    if (const geo_status st = geo_owner_guard_point(ctx_.points, id, owner);
        st != GEO_OK) {
        return ToGrpcStatus(st);
    }

    /* Rimozione protetta (A04): un punto referenziato da una faccia è rifiutato
     * senza effetti collaterali (geo_points_delete, C08). */
    const geo_status st = point_delete(ctx_, id);
    return (st == GEO_OK) ? grpc::Status::OK : ToGrpcStatus(st);
}

/* ------------------------------------------------------------- Figures */

grpc::Status FiguresService::CreateFigure(grpc::ServerContext *context,
                                          const geometry::v1::CreateFigureRequest *request,
                                          geometry::v1::CreateFigureResponse *response)
{
    geo_owner_id owner;
    if (const geo_status st = Authorize(ctx_, context, owner); st != GEO_OK) {
        return Unauthenticated();
    }

    /* CreateFigureRequest porta solo la label (E01): "" = assente, che
     * geo_figures_create rifiuta (INVALID_ARGUMENT, UC-07). Il servizio
     * assegna l'id e scrive owner nel record (A09). */
    geo_figure_record rec;
    const geo_status st = figure_create(ctx_, request->label().c_str(), owner, rec);
    if (st != GEO_OK) {
        return ToGrpcStatus(st);
    }
    FillFigure(response->mutable_figure(), rec);
    return grpc::Status::OK;
}

grpc::Status FiguresService::AddFace(grpc::ServerContext *context,
                                     const geometry::v1::AddFaceRequest *request,
                                     geometry::v1::AddFaceResponse *response)
{
    geo_owner_id owner;
    if (const geo_status st = Authorize(ctx_, context, owner); st != GEO_OK) {
        return Unauthenticated();
    }

    geo_figure_id figure;
    figure.value = request->figure_id().value();

    if (const geo_status st = geo_owner_guard_figure(ctx_.figures, figure, owner);
        st != GEO_OK) {
        return ToGrpcStatus(st);
    }

    /* Traduzione Face -> mirror C (E05): vertex_ids repeated di PointId
     * (uint64), override di colore come message field (A08). Il cap del mirror
     * (GEO_FACE_VERTEX_MAX) va rispettato PRIMA della copia: oltre il cap la
     * faccia è fuori MVP (A03) e il mirror non deve leggere oltre l'array. */
    const geometry::v1::Face &pf = request->face();
    if (pf.vertex_ids_size() > GEO_FACE_VERTEX_MAX) {
        return ToGrpcStatus(GEO_ERR_INVALID_ARG);
    }
    geo_contract_face face;
    face.vertex_count = static_cast<size_t>(pf.vertex_ids_size());
    for (int i = 0; i < pf.vertex_ids_size(); ++i) {
        face.vertex_ids[i] = pf.vertex_ids(i).value();
    }
    face.has_color = pf.has_color() ? 1 : 0;
    if (face.has_color) {
        face.color.r = pf.color().r();
        face.color.g = pf.color().g();
        face.color.b = pf.color().b();
    }

    /* geo_figures_add_face (C12) valida riferimenti, duplicati, collinearità e
     * ownership figura-punto; l'eventuale override di colore è applicato
     * dall'handler E10 sull'indice appena creato. */
    geo_figure_record rec;
    const geo_status st = figure_add_face(ctx_, figure, face, rec);
    if (st != GEO_OK) {
        return ToGrpcStatus(st);
    }
    FillFigure(response->mutable_figure(), rec);
    return grpc::Status::OK;
}

grpc::Status FiguresService::SetFigureColor(grpc::ServerContext *context,
                                            const geometry::v1::SetFigureColorRequest *request,
                                            geometry::v1::SetFigureColorResponse *response)
{
    geo_owner_id owner;
    if (const geo_status st = Authorize(ctx_, context, owner); st != GEO_OK) {
        return Unauthenticated();
    }

    geo_figure_id figure;
    figure.value = request->figure_id().value();

    if (const geo_status st = geo_owner_guard_figure(ctx_.figures, figure, owner);
        st != GEO_OK) {
        return ToGrpcStatus(st);
    }

    /* La validazione dei canali [0,255] dei uint32 protobuf è dell'adapter
     * colori E07 (il dominio è uint8_t e non la conosce, A08). */
    geo_contract_color color;
    color.r = request->color().r();
    color.g = request->color().g();
    color.b = request->color().b();

    geo_figure_record rec;
    const geo_status st = figure_set_color(ctx_, figure, color, rec);
    if (st != GEO_OK) {
        return ToGrpcStatus(st);
    }
    FillFigure(response->mutable_figure(), rec);
    return grpc::Status::OK;
}

grpc::Status FiguresService::SetFaceColor(grpc::ServerContext *context,
                                          const geometry::v1::SetFaceColorRequest *request,
                                          geometry::v1::SetFaceColorResponse *response)
{
    geo_owner_id owner;
    if (const geo_status st = Authorize(ctx_, context, owner); st != GEO_OK) {
        return Unauthenticated();
    }

    geo_figure_id figure;
    figure.value = request->figure_id().value();

    if (const geo_status st = geo_owner_guard_figure(ctx_.figures, figure, owner);
        st != GEO_OK) {
        return ToGrpcStatus(st);
    }

    geo_contract_color color;
    color.r = request->color().r();
    color.g = request->color().g();
    color.b = request->color().b();

    /* La faccia è targetizzata per indice nell'array della figura (A08: il
     * dominio non ha un id di faccia); indice inesistente -> NOT_FOUND. */
    geo_figure_record rec;
    const geo_status st = figure_set_face_color(ctx_, figure,
                                                request->face_index(), color, rec);
    if (st != GEO_OK) {
        return ToGrpcStatus(st);
    }
    FillFigure(response->mutable_figure(), rec);
    return grpc::Status::OK;
}

/* ------------------------------------------------------------ Geometry */

grpc::Status GeometryService::ComputeArea(grpc::ServerContext *context,
                                          const geometry::v1::ComputeAreaRequest *request,
                                          geometry::v1::ComputeAreaResponse *response)
{
    geo_owner_id owner;
    if (const geo_status st = Authorize(ctx_, context, owner); st != GEO_OK) {
        return Unauthenticated();
    }

    geo_figure_id figure;
    figure.value = request->figure_id().value();

    if (const geo_status st = geo_owner_guard_figure(ctx_.figures, figure, owner);
        st != GEO_OK) {
        return ToGrpcStatus(st);
    }

    double area = 0.0;
    const geo_status st = compute_area(ctx_, figure, area);
    if (st != GEO_OK) {
        return ToGrpcStatus(st);
    }
    response->set_area(area);
    return grpc::Status::OK;
}

grpc::Status GeometryService::ComputeVolume(grpc::ServerContext *context,
                                            const geometry::v1::ComputeVolumeRequest *request,
                                            geometry::v1::ComputeVolumeResponse *response)
{
    geo_owner_id owner;
    if (const geo_status st = Authorize(ctx_, context, owner); st != GEO_OK) {
        return Unauthenticated();
    }

    geo_figure_id figure;
    figure.value = request->figure_id().value();

    if (const geo_status st = geo_owner_guard_figure(ctx_.figures, figure, owner);
        st != GEO_OK) {
        return ToGrpcStatus(st);
    }

    double volume = 0.0;
    const geo_status st = compute_volume(ctx_, figure, volume);
    if (st != GEO_OK) {
        return ToGrpcStatus(st);
    }
    response->set_volume(volume);
    return grpc::Status::OK;
}

} /* namespace svc */
} /* namespace geo */
