/*
 * geo_services_grpc.h — adapter gRPC dei servizi (E14).
 *
 * Le classi Service generate dal codegen protobuf (geometry::v1::Auth::Service,
 * Points::Service, Figures::Service, Geometry::Service) sono classi astratte
 * con un metodo virtuale per RPC. Questo header dichiara le implementazioni
 * concrete (AuthService, PointsService, FiguresService, GeometryService) che
 * incapsulano gli handler di geo_services.h (E10): traducono il wire protobuf
 * nel mirror C / record di dominio, applicano le guardie di confine F10
 * (autenticazione) e F12 (ownership) e mappano l'esito con la tabella E12
 * (geo_contract_status_to_grpc, cast numerico su grpc::StatusCode) e i messaggi
 * sicuri.
 *
 * Il contratto delle guardie è quello documentato in geo_services.h (E10) e
 * geo_auth_guard.h/geo_owner_guard.h (F10/F12):
 *  - Register/Login sono anonime (A10): nessuna guardia.
 *  - ogni altra RPC estrae l'header `authorization` dai metadata, chiama
 *    geo_auth_check_context (F10) e su rifiuto risponde UNAUTHENTICATED senza
 *    invocare l'handler (fail-secure, invariante X3 di A15);
 *  - le RPC che targetizzano una risorsa per id chiamano la guardia di
 *    ownership (F12) PRIMA dell'handler: risorsa altrui e inesistente collassano
 *    su NOT_FOUND uniforme (anti-enumerazione A09) e l'handler non viene
 *    invocato;
 *  - gli handler che CREANO una risorsa (CreatePoint, CreateFigure) ricevono
 *    l'id dal contesto autenticato e lo scrivono nel record (A09).
 *
 * Il contesto dei servizi (service_context) è posseduto dal chiamante (il main
 * del server, l'harness degli integration test): le classi tengono un
 * riferimento e non possiedono nulla. La concorrenza è del framework gRPC; il
 * dominio è a thread singolo (STANDARD-C.md §1).
 *
 * Header C++-only: consumato dal main (src/server/main.cpp, E14) e dagli
 * integration test (test/integration, E14). Le implementazioni dei metodi sono
 * in geo_services_grpc.cpp.
 */

#ifndef GEO_SERVICES_GRPC_H
#define GEO_SERVICES_GRPC_H

#include "geo_services.h" /* service_context (E10), il contratto del wiring */

#include "geometry/v1/auth.grpc.pb.h"
#include "geometry/v1/figures.grpc.pb.h"
#include "geometry/v1/geometry.grpc.pb.h"
#include "geometry/v1/points.grpc.pb.h"

namespace geo {
namespace svc {

/*
 * Servizio Auth (auth.proto): Register (UC-01) e Login (UC-02), gli unici
 * metodi anonimi del contratto (A10). Register produce il solo id opaco;
 * Login produce il token opaco da presentare come Bearer (A10, F08).
 */
class AuthService final : public geometry::v1::Auth::Service {
public:
    explicit AuthService(service_context &ctx) : ctx_(ctx) {}

    grpc::Status Register(grpc::ServerContext *context,
                          const geometry::v1::RegisterRequest *request,
                          geometry::v1::RegisterResponse *response) override;

    grpc::Status Login(grpc::ServerContext *context,
                       const geometry::v1::LoginRequest *request,
                       geometry::v1::LoginResponse *response) override;

private:
    service_context &ctx_;
};

/*
 * Servizio Points (points.proto): CreatePoint (UC-03, crea risorsa), MovePoint
 * (UC-04) e DeletePoint (UC-05, rimozione protetta A04). Tutte protette:
 * ownership F12 prima di MovePoint/DeletePoint.
 */
class PointsService final : public geometry::v1::Points::Service {
public:
    explicit PointsService(service_context &ctx) : ctx_(ctx) {}

    grpc::Status CreatePoint(grpc::ServerContext *context,
                             const geometry::v1::CreatePointRequest *request,
                             geometry::v1::CreatePointResponse *response) override;

    grpc::Status MovePoint(grpc::ServerContext *context,
                           const geometry::v1::MovePointRequest *request,
                           geometry::v1::MovePointResponse *response) override;

    grpc::Status DeletePoint(grpc::ServerContext *context,
                             const geometry::v1::DeletePointRequest *request,
                             geometry::v1::DeletePointResponse *response) override;

private:
    service_context &ctx_;
};

/*
 * Servizio Figures (figures.proto): CreateFigure (UC-07), AddFace (UC-08),
 * SetFigureColor (UC-14), SetFaceColor (UC-15). Tutte protette: ownership F12
 * prima degli handler per-id.
 */
class FiguresService final : public geometry::v1::Figures::Service {
public:
    explicit FiguresService(service_context &ctx) : ctx_(ctx) {}

    grpc::Status CreateFigure(grpc::ServerContext *context,
                              const geometry::v1::CreateFigureRequest *request,
                              geometry::v1::CreateFigureResponse *response) override;

    grpc::Status AddFace(grpc::ServerContext *context,
                         const geometry::v1::AddFaceRequest *request,
                         geometry::v1::AddFaceResponse *response) override;

    grpc::Status SetFigureColor(grpc::ServerContext *context,
                                const geometry::v1::SetFigureColorRequest *request,
                                geometry::v1::SetFigureColorResponse *response) override;

    grpc::Status SetFaceColor(grpc::ServerContext *context,
                              const geometry::v1::SetFaceColorRequest *request,
                              geometry::v1::SetFaceColorResponse *response) override;

private:
    service_context &ctx_;
};

/*
 * Servizio Geometry (geometry.proto): ComputeArea (UC-12) e ComputeVolume
 * (UC-13). Tutte protette: ownership F12 prima degli handler.
 */
class GeometryService final : public geometry::v1::Geometry::Service {
public:
    explicit GeometryService(service_context &ctx) : ctx_(ctx) {}

    grpc::Status ComputeArea(grpc::ServerContext *context,
                             const geometry::v1::ComputeAreaRequest *request,
                             geometry::v1::ComputeAreaResponse *response) override;

    grpc::Status ComputeVolume(grpc::ServerContext *context,
                               const geometry::v1::ComputeVolumeRequest *request,
                               geometry::v1::ComputeVolumeResponse *response) override;

private:
    service_context &ctx_;
};

} /* namespace svc */
} /* namespace geo */

#endif /* GEO_SERVICES_GRPC_H */
