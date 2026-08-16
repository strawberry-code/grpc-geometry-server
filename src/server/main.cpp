/*
 * main.cpp — processo server (B07, avvio gRPC in E14).
 *
 * Wiring del processo: crea la porta repository (backend SQLite, A13/D05), i
 * servizi di dominio (geo_points, geo_figures), lo store sessioni/token
 * (geo_session, F08) e compone il service_context che gli handler di
 * geo_services.h (E10) consumano.
 *
 * Avvio del server gRPC (E14): quando gRPC è installato (B11) e l'adapter
 * generato esiste, il main costruisce il grpc::ServerBuilder, registra i
 * quattro servizi (Auth, Points, Figures, Geometry — le classi geo::svc::*
 * di geo_services_grpc.h che incapsulano gli handler di geo_services.h con le
 * guardie F10/F12) e chiama BuildAndStart() + Wait(). Il gate è la macro
 * GEO_HAVE_GRPC, definita da src/server/CMakeLists.txt quando il target
 * gRPC::grpc++ esiste (transport lo porta in PUBLIC da B11): senza gRPC il
 * main resta l'eseguibile minimo di B07, che documenta il wiring e termina 0.
 * Il binding è localhost:50051 in chiaro (A13: TLS fuori MVP).
 *
 * La persistenza: lo store SQLite accetta un percorso come primo argomento;
 * senza argomento apre un database in memoria. Il server MVP crea lo store a
 * ogni processo (debito dichiarato in F06: il contatore degli id utente riparte
 * da 1 a ogni riavvio, quindi non collide con id persistiti di una sessione
 * precedente).
 */

#include "geo_services.h" /* service_context (E10), il contratto del wiring */

#ifdef GEO_HAVE_GRPC
#include "geo_services_grpc.h" /* le classi geo::svc::*Service (E14) */
#include <grpcpp/ext/proto_server_reflection_plugin.h> /* reflection per grpcurl (OPS) */
#include <grpcpp/grpcpp.h>
#include <memory> /* std::unique_ptr */
#endif

#include <cstdio>

int main(int argc, char **argv)
{
    geo_points points;
    geo_figures figures;
    geo_store *store;
    geo_session *sessions;
    geo::svc::service_context ctx;

    /* Servizi di dominio: registri in memoria a cap fisso, nessuna allocazione
     * (C04/C10). Vivono per l'intero processo nello stack di main. */
    geo_points_init(&points);
    geo_figures_init(&figures);

    /* Porta repository (D01/D05): backend SQLite. path NULL o ":memory:" apre
     * un database in memoria, altrimenti un file (persistenza su disco). */
    store = geo_store_create((argc > 1) ? argv[1] : NULL);
    if (store == NULL) {
        std::fprintf(stderr, "geo_store_create fallita: store non disponibile\n");
        return 1;
    }

    /* Store sessioni/token (F08): token opachi 32 byte hex, TTL 24h, in
     * memoria (A10). */
    sessions = geo_session_create();
    if (sessions == NULL) {
        std::fprintf(stderr, "geo_session_create fallita: sessioni non disponibili\n");
        geo_store_destroy(store);
        return 1;
    }

    /* Contesto degli handler di geo_services.h (E10). I puntatori non sono
     * posseduti dal contesto: vivono in main per l'intero processo; il dominio
     * è a thread singolo (STANDARD-C.md §1), la concorrenza starà al confine
     * gRPC (E14). */
    ctx.points = &points;
    ctx.figures = &figures;
    ctx.store = store;
    ctx.sessions = sessions;

    std::fprintf(stderr, "wiring pronto: store%s, punti, figure, sessioni\n",
                 (argc > 1) ? " su file" : " in memoria");

#ifdef GEO_HAVE_GRPC
    /* Server gRPC (E14). Le classi geo::svc::*Service incapsulano gli handler
     * di geo_services.h con le guardie F10 (autenticazione) e F12 (ownership),
     * e mappano l'esito con la tabella E12: l'avvio qui sotto le registra sul
     * grpc::ServerBuilder. Binding localhost:50051 in chiaro (A13: TLS fuori
     * MVP). BuildAndStart fallisce solo per errore di configurazione: guasto
     * visibile, il processo esce 1 senza servizi parziali. */
    geo::svc::AuthService auth_service(ctx);
    geo::svc::PointsService points_service(ctx);
    geo::svc::FiguresService figures_service(ctx);
    geo::svc::GeometryService geometry_service(ctx);

    /* Reflection gRPC (grpcurl list/describe): il plugin registra il servizio di
     * reflection sul builder. Da chiamare prima di BuildAndStart. Richiede il
     * link a grpc++_reflection (src/server/CMakeLists.txt). */
    grpc::reflection::InitProtoReflectionServerBuilderPlugin();

    grpc::ServerBuilder builder;
    builder.AddListeningPort("localhost:50051", grpc::InsecureServerCredentials());
    builder.RegisterService(&auth_service);
    builder.RegisterService(&points_service);
    builder.RegisterService(&figures_service);
    builder.RegisterService(&geometry_service);

    std::unique_ptr<grpc::Server> server = builder.BuildAndStart();
    if (server == nullptr) {
        std::fprintf(stderr, "avvio server gRPC fallito: BuildAndStart ha restituito nullptr\n");
        geo_session_destroy(sessions);
        geo_store_destroy(store);
        return 1;
    }

    std::fprintf(stderr, "server gRPC in ascolto su localhost:50051\n");
    server->Wait(); /* Blocca finché non arriva un segnale di terminazione. */

    geo_session_destroy(sessions);
    geo_store_destroy(store);
    return 0;
#else
    /* Gate gRPC spento (src/server/CMakeLists.txt): il target transport non
     * porta gRPC e l'adapter non esiste nel build. Il main documenta il wiring
     * e termina: è l'eseguibile minimo di B07. */
    std::fprintf(stderr, "wiring pronto senza gRPC (B07): termino\n");

    geo_session_destroy(sessions);
    geo_store_destroy(store);
    return 0;
#endif
}
