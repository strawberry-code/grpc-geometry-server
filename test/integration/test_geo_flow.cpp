/*
 * test_geo_flow.cpp — integration test del flusso F-F su RPC gRPC reali (E14).
 *
 * È la trasposizione su canale reale (TCP/HTTP2 su localhost, harness B09) del
 * flusso geometrico di F13 (test/unit/test_geo_flow.cpp), che a livello di
 * servizio è già coperto dalla suite unit. Qui l'oggetto in prova è l'adapter
 * gRPC generato da E14: le classi geo::svc::*Service (geo_services_grpc.{h,cpp})
 * che traducono il wire protobuf nel mirror C / record di dominio, applicano le
 * guardie F10 (autenticazione) e F12 (ownership) e mappano l'esito con la
 * tabella E12. I test unit di F13 rimangono: sono il livello unit della
 * piramide (A14); questa suite è il livello 3, il confine gRPC vero.
 *
 * Scenario coperto (un server in-process per suite, A14):
 *   1. RPC protetta senza token -> UNAUTHENTICATED, nessun handler invocato (F10);
 *   2. Register (id assegnato) + duplicato -> ALREADY_EXISTS (mapping auth E14);
 *   3. Login -> token opaco hex 64 (F08);
 *   4. flusso geometrico del cubo unitario (A03/A05): 8 punti, figura, 6 facce,
 *      area 6, volume 1;
 *   5. colori: figura (UC-14) e override di faccia (UC-15), precedenza A08;
 *   6. ownership: un secondo utente accede alla figura del primo -> NOT_FOUND
 *      uniforme (F12, anti-enumerazione A09);
 *   7. volume su figura piana (triangolo) -> FAILED_PRECONDITION (A05/A07/E12);
 *   8. MovePoint (C05/C06) e DeletePoint di un punto referenziato -> protetto
 *      (INVALID_ARGUMENT, A04).
 *
 * I client sono i client stub generati (geometry::v1::*::Stub); il server
 * in-process registra i quattro servizi. Il bearer è iniettato nei metadata con
 * SetBearerToken (integration_harness.h). Nessuna gestione di processo: il
 * harness avvia e ferma il server (RAII).
 */

#include "integration_harness.h"

#include "geo_services.h"       /* service_context (E10) */
#include "geo_services_grpc.h"  /* le classi geo::svc::*Service (E14) */

#include "geometry/v1/auth.grpc.pb.h"
#include "geometry/v1/figures.grpc.pb.h"
#include "geometry/v1/geometry.grpc.pb.h"
#include "geometry/v1/points.grpc.pb.h"

#include <grpcpp/grpcpp.h>

#include <cmath>      /* std::fabs */
#include <cstdio>
#include <exception>  /* std::exception (wrapper di main) */
#include <memory>
#include <string>

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(cond)                                                       \
    do {                                                                  \
        ++g_checks;                                                       \
        if (!(cond)) {                                                    \
            ++g_failures;                                                 \
            std::fprintf(stderr, "CHECK fallito (riga %d): %s\n",         \
                         __LINE__, #cond);                                \
        }                                                                 \
    } while (0)

/* Confronto in tolleranza (A06): il round-trip protobuf del double è senza
 * perdita (IEEE 754), quindi 1e-9 è un margine ampio sul rumore dei calcoli. */
bool Near(double a, double b)
{
    return std::fabs(a - b) <= 1e-9;
}

/* Riempie un ClientContext con il bearer se token non vuota (A09).
 * grpc::ClientContext non è copiabile né spostabile (API gRPC): il contesto si
 * costruisce al call site e si passa qui per riferimento. */
void AddBearer(grpc::ClientContext &ctx, const std::string &token)
{
    if (!token.empty()) {
        geo::test::SetBearerToken(ctx, token);
    }
}

/* Registra un utente e ne emette il token (flusso UC-01/02). Scrive l'id nel
 * parametro opzionale. Fallisce il test se Register o Login non sono ok. */
std::string RegisterAndLogin(geometry::v1::Auth::Stub &auth,
                             const char *username, const char *password,
                             uint64_t *out_user_id)
{
    {
        grpc::ClientContext ctx;
        geometry::v1::RegisterRequest req;
        req.set_username(username);
        req.set_password(password);
        geometry::v1::RegisterResponse resp;
        grpc::Status st = auth.Register(&ctx, req, &resp);
        CHECK(st.ok());
        if (out_user_id != nullptr) {
            *out_user_id = resp.user_id().value();
        }
    }
    {
        grpc::ClientContext ctx;
        geometry::v1::LoginRequest req;
        req.set_username(username);
        req.set_password(password);
        geometry::v1::LoginResponse resp;
        grpc::Status st = auth.Login(&ctx, req, &resp);
        CHECK(st.ok());
        CHECK(resp.token().size() == 64); /* 32 byte hex minuscoli, A10 */
        return resp.token();
    }
}

/* Crea gli 8 punti del cubo unitario di A (base z=0, top z=1), ordine del
 * pattern C15/F13: (0,0,0) (1,0,0) (1,1,0) (0,1,0) (0,0,1) (1,0,1) (1,1,1)
 * (0,1,1). Scrive gli id in pids. */
void CreateCubePoints(geometry::v1::Points::Stub &points, const std::string &token,
                      uint64_t pids[8])
{
    static const double kCube[8][3] = {
        {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {1.0, 1.0, 0.0}, {0.0, 1.0, 0.0},
        {0.0, 0.0, 1.0}, {1.0, 0.0, 1.0}, {1.0, 1.0, 1.0}, {0.0, 1.0, 1.0}
    };
    for (int i = 0; i < 8; ++i) {
        grpc::ClientContext ctx;
        AddBearer(ctx, token);
        geometry::v1::CreatePointRequest req;
        req.mutable_coords()->set_x(kCube[i][0]);
        req.mutable_coords()->set_y(kCube[i][1]);
        req.mutable_coords()->set_z(kCube[i][2]);
        geometry::v1::CreatePointResponse resp;
        grpc::Status st = points.CreatePoint(&ctx, req, &resp);
        CHECK(st.ok());
        pids[i] = resp.point().point_id().value();
        CHECK(pids[i] != 0);
    }
}

/* Aggiunge una faccia da 4 vertici (indici in faces) alla figura fid. */
void AddQuadFace(geometry::v1::Figures::Stub &figures, const std::string &token,
                 uint64_t fid, const uint64_t pids[8], const int faces[4])
{
    grpc::ClientContext ctx;
    AddBearer(ctx, token);
    geometry::v1::AddFaceRequest req;
    req.mutable_figure_id()->set_value(fid);
    for (int j = 0; j < 4; ++j) {
        req.mutable_face()->add_vertex_ids()->set_value(pids[faces[j]]);
    }
    geometry::v1::AddFaceResponse resp;
    grpc::Status st = figures.AddFace(&ctx, req, &resp);
    CHECK(st.ok());
}

/* Esegue il flusso di test. Separato da main perché le stub gRPC possono
 * lanciare eccezioni (bugprone-exception-escape: main non deve farle uscire):
 * main è un wrapper sottile che le converte in esito 1. */
int RunFlow()
{
    /* Servizi di dominio e store sessioni (come nel main del server, B07/E14).
     * Nomi distinti dagli stub client qui sotto (points/figures): le variabili
     * di dominio e i client gRPC vivono nello stesso scope di main. */
    geo_points domain_points;
    geo_figures domain_figures;
    geo_store *store = geo_store_create(NULL);
    geo_session *sessions = geo_session_create();
    if (store == NULL || sessions == NULL) {
        std::fprintf(stderr, "integration geo_flow: store o sessioni non disponibili\n");
        if (store != NULL) {
            geo_store_destroy(store);
        }
        return 1;
    }
    geo_points_init(&domain_points);
    geo_figures_init(&domain_figures);

    geo::svc::service_context ctx;
    ctx.points = &domain_points;
    ctx.figures = &domain_figures;
    ctx.store = store;
    ctx.sessions = sessions;

    /* Servizi gRPC (E14): tengono un riferimento a ctx, che vive qui per tutta
     * la suite; il harness registra i puntatori e li tiene fino al distruttore. */
    geo::svc::AuthService auth_svc(ctx);
    geo::svc::PointsService points_svc(ctx);
    geo::svc::FiguresService figures_svc(ctx);
    geo::svc::GeometryService geometry_svc(ctx);

    geo::test::TestServer server(
        {&auth_svc, &points_svc, &figures_svc, &geometry_svc});
    if (server.port() <= 0) {
        std::fprintf(stderr, "integration geo_flow: server in-process non in ascolto\n");
        geo_session_destroy(sessions);
        geo_store_destroy(store);
        return 1;
    }
    std::shared_ptr<grpc::Channel> channel = geo::test::MakeChannel(server.port());

    geometry::v1::Auth::Stub auth(channel);
    geometry::v1::Points::Stub points(channel);
    geometry::v1::Figures::Stub figures(channel);
    geometry::v1::Geometry::Stub geometry(channel);

    /* 1. RPC protetta senza token -> UNAUTHENTICATED, handler non invocato (F10,
     * invariante X3 di A15). */
    {
        grpc::ClientContext ctx_client; /* nessun bearer */
        geometry::v1::CreatePointRequest req;
        req.mutable_coords()->set_x(1.0);
        geometry::v1::CreatePointResponse resp;
        grpc::Status st = points.CreatePoint(&ctx_client, req, &resp);
        CHECK(st.error_code() == grpc::StatusCode::UNAUTHENTICATED);
    }

    /* 2/3. Registrazione (id opaco) e login (token hex 64) di alice. */
    uint64_t alice_id = 0;
    std::string alice = RegisterAndLogin(auth, "alice", "password-segreta", &alice_id);
    CHECK(alice_id != 0);

    /* Duplicato alla registrazione -> ALREADY_EXISTS (mapping auth del confine,
     * E14: GEO_ERR_CONFLICT del dominio, che E12 mappa su ABORTED, qui diventa
     * ALREADY_EXISTS per il layer credenziali, A10/F06). */
    {
        grpc::ClientContext ctx_client;
        geometry::v1::RegisterRequest req;
        req.set_username("alice");
        req.set_password("password-segreta");
        geometry::v1::RegisterResponse resp;
        grpc::Status st = auth.Register(&ctx_client, req, &resp);
        CHECK(st.error_code() == grpc::StatusCode::ALREADY_EXISTS);
    }

    /* Login con password errata -> UNAUTHENTICATED uniforme (anti-enumerazione
     * A10/M2.3: il messaggio non rivela se lo username esiste). */
    {
        grpc::ClientContext ctx_client;
        geometry::v1::LoginRequest req;
        req.set_username("alice");
        req.set_password("password-sbagliata");
        geometry::v1::LoginResponse resp;
        grpc::Status st = auth.Login(&ctx_client, req, &resp);
        CHECK(st.error_code() == grpc::StatusCode::UNAUTHENTICATED);
    }

    /* 4. Flusso geometrico: cubo unitario, area 6, volume 1 (A03/A05). */
    uint64_t pids[8];
    CreateCubePoints(points, alice, pids);

    uint64_t fid = 0;
    {
        grpc::ClientContext ctx_client;
        AddBearer(ctx_client, alice);
        geometry::v1::CreateFigureRequest req;
        req.set_label("cubo");
        geometry::v1::CreateFigureResponse resp;
        grpc::Status st = figures.CreateFigure(&ctx_client, req, &resp);
        CHECK(st.ok());
        fid = resp.figure().figure_id().value();
        CHECK(fid != 0);
        CHECK(resp.figure().label() == "cubo");
    }

    /* Le 6 facce del cubo, normali uscenti (stesso ordine di C15/F13). */
    static const int kFaces[6][4] = {
        {0, 3, 2, 1}, /* base z=0, n=(0,0,-1) */
        {4, 5, 6, 7}, /* top  z=1, n=(0,0, 1) */
        {0, 1, 5, 4}, /* y=0,      n=(0,-1,0) */
        {2, 3, 7, 6}, /* y=1,      n=(0, 1,0) */
        {0, 4, 7, 3}, /* x=0,      n=(-1,0,0) */
        {1, 2, 6, 5}  /* x=1,      n=( 1,0,0) */
    };
    for (int i = 0; i < 6; ++i) {
        AddQuadFace(figures, alice, fid, pids, kFaces[i]);
    }

    {
        grpc::ClientContext ctx_client;
        AddBearer(ctx_client, alice);
        geometry::v1::ComputeAreaRequest req;
        req.mutable_figure_id()->set_value(fid);
        geometry::v1::ComputeAreaResponse resp;
        grpc::Status st = geometry.ComputeArea(&ctx_client, req, &resp);
        CHECK(st.ok());
        CHECK(Near(resp.area(), 6.0));
    }
    {
        grpc::ClientContext ctx_client;
        AddBearer(ctx_client, alice);
        geometry::v1::ComputeVolumeRequest req;
        req.mutable_figure_id()->set_value(fid);
        geometry::v1::ComputeVolumeResponse resp;
        grpc::Status st = geometry.ComputeVolume(&ctx_client, req, &resp);
        CHECK(st.ok());
        CHECK(Near(resp.volume(), 1.0));
    }

    /* 5. Colori: colore di figura (UC-14) e override di faccia (UC-15). La
     * precedenza eff(fig,f) di A08 è verificata sullo stato letto dalla
     * risposta: la faccia 0 (con override) espone il colore proprio, il colore
     * di figura resta il default per le altre. */
    {
        grpc::ClientContext ctx_client;
        AddBearer(ctx_client, alice);
        geometry::v1::SetFigureColorRequest req;
        req.mutable_figure_id()->set_value(fid);
        req.mutable_color()->set_r(10);
        req.mutable_color()->set_g(20);
        req.mutable_color()->set_b(30);
        geometry::v1::SetFigureColorResponse resp;
        grpc::Status st = figures.SetFigureColor(&ctx_client, req, &resp);
        CHECK(st.ok());
        CHECK(resp.figure().has_color());
        CHECK(resp.figure().color().r() == 10);
        CHECK(resp.figure().color().g() == 20);
        CHECK(resp.figure().color().b() == 30);
    }
    {
        grpc::ClientContext ctx_client;
        AddBearer(ctx_client, alice);
        geometry::v1::SetFaceColorRequest req;
        req.mutable_figure_id()->set_value(fid);
        req.set_face_index(0);
        req.mutable_color()->set_r(200);
        req.mutable_color()->set_g(0);
        req.mutable_color()->set_b(0);
        geometry::v1::SetFaceColorResponse resp;
        grpc::Status st = figures.SetFaceColor(&ctx_client, req, &resp);
        CHECK(st.ok());
        CHECK(resp.figure().faces_size() == 6);
        CHECK(resp.figure().faces(0).has_color());
        CHECK(resp.figure().faces(0).color().r() == 200);
    }

    /* 6. Ownership (F12, anti-enumerazione A09): bob accede alla figura di
     * alice -> NOT_FOUND uniforme, identico all'id inesistente. */
    std::string bob = RegisterAndLogin(auth, "bob", "password-segreta", nullptr);
    {
        grpc::ClientContext ctx_client;
        AddBearer(ctx_client, bob);
        geometry::v1::ComputeVolumeRequest req;
        req.mutable_figure_id()->set_value(fid);
        geometry::v1::ComputeVolumeResponse resp;
        grpc::Status st = geometry.ComputeVolume(&ctx_client, req, &resp);
        CHECK(st.error_code() == grpc::StatusCode::NOT_FOUND);
    }

    /* 7. Volume su figura piana aperta (triangolo, A03): FAILED_PRECONDITION
     * "volume non calcolabile" (A05/A07/E12). */
    {
        uint64_t tri[3];
        {
            const double kTri[3][3] = {{0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}};
            for (int i = 0; i < 3; ++i) {
                grpc::ClientContext c;
                AddBearer(c, bob);
                geometry::v1::CreatePointRequest req;
                req.mutable_coords()->set_x(kTri[i][0]);
                req.mutable_coords()->set_y(kTri[i][1]);
                req.mutable_coords()->set_z(kTri[i][2]);
                geometry::v1::CreatePointResponse resp;
                grpc::Status st = points.CreatePoint(&c, req, &resp);
                CHECK(st.ok());
                tri[i] = resp.point().point_id().value();
            }
        }
        uint64_t tri_fid = 0;
        {
            grpc::ClientContext c;
            AddBearer(c, bob);
            geometry::v1::CreateFigureRequest req;
            req.set_label("triangolo");
            geometry::v1::CreateFigureResponse resp;
            grpc::Status st = figures.CreateFigure(&c, req, &resp);
            CHECK(st.ok());
            tri_fid = resp.figure().figure_id().value();
        }
        {
            grpc::ClientContext c;
            AddBearer(c, bob);
            geometry::v1::AddFaceRequest req;
            req.mutable_figure_id()->set_value(tri_fid);
            for (int j = 0; j < 3; ++j) {
                req.mutable_face()->add_vertex_ids()->set_value(tri[j]);
            }
            geometry::v1::AddFaceResponse resp;
            grpc::Status st = figures.AddFace(&c, req, &resp);
            CHECK(st.ok());
        }
        {
            grpc::ClientContext c;
            AddBearer(c, bob);
            geometry::v1::ComputeVolumeRequest req;
            req.mutable_figure_id()->set_value(tri_fid);
            geometry::v1::ComputeVolumeResponse resp;
            grpc::Status st = geometry.ComputeVolume(&c, req, &resp);
            CHECK(st.error_code() == grpc::StatusCode::FAILED_PRECONDITION);
        }
    }

    /* 8. MovePoint (UC-04: spostamento in place, id immutabile) e rimozione
     * protetta (A04): un punto referenziato da una faccia è rifiutato con
     * INVALID_ARGUMENT (mapping E12 del GEO_ERR_INVALID_ARG di C08). */
    {
        grpc::ClientContext ctx_client;
        AddBearer(ctx_client, alice);
        geometry::v1::MovePointRequest req;
        req.mutable_point_id()->set_value(pids[0]);
        req.mutable_coords()->set_x(2.0);
        req.mutable_coords()->set_y(0.0);
        req.mutable_coords()->set_z(0.0);
        geometry::v1::MovePointResponse resp;
        grpc::Status st = points.MovePoint(&ctx_client, req, &resp);
        CHECK(st.ok());
        CHECK(resp.point().point_id().value() == pids[0]);
        CHECK(Near(resp.point().coords().x(), 2.0));
    }
    {
        grpc::ClientContext ctx_client;
        AddBearer(ctx_client, alice);
        geometry::v1::DeletePointRequest req;
        req.mutable_point_id()->set_value(pids[0]);
        geometry::v1::DeletePointResponse resp;
        grpc::Status st = points.DeletePoint(&ctx_client, req, &resp);
        CHECK(st.error_code() == grpc::StatusCode::INVALID_ARGUMENT);
    }

    geo_session_destroy(sessions);
    geo_store_destroy(store);

    if (g_failures != 0) {
        std::fprintf(stderr, "integration geo_flow: %d/%d check falliti\n",
                     g_failures, g_checks);
        return 1;
    }
    std::printf("integration geo_flow ok: %d check superati su RPC gRPC reali\n",
                g_checks);
    return 0;
}

} /* namespace */

/* Wrapper di RunFlow: converte le eccezioni delle stub gRPC in un esito 1
 * pulito, senza lasciarle uscire da main (bugprone-exception-escape). */
int main()
{
    try {
        return RunFlow();
    } catch (const std::exception &exc) {
        std::fprintf(stderr, "integration geo_flow: eccezione: %s\n", exc.what());
        return 1;
    } catch (...) {
        std::fprintf(stderr, "integration geo_flow: eccezione sconosciuta\n");
        return 1;
    }
}
