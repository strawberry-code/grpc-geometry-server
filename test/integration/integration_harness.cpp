/*
 * integration_harness.cpp — implementazione del server in-process per gli
 * integration test (B09). Il contratto è in integration_harness.h.
 */

#include "integration_harness.h"

#include <grpcpp/grpcpp.h>

#include <chrono>
#include <cstdio>
#include <memory>

namespace geo {
namespace test {

/* services per valore è deliberato: il costruttore è chiamato una volta per
 * suite (A14) e la copia del vector di puntatori è irrilevante; una firma
 * const-ref non vale il cambio di API per una micro-ottimizzazione. */
TestServer::TestServer(std::vector<grpc::Service *> services) // NOLINT(performance-unnecessary-value-param)
{
    grpc::ServerBuilder builder;
    /* Porta 0: il sistema assegna una porta effimera libera; il valore scelto
     * arriva in port_ dopo BuildAndStart (out-param di AddListeningPort). */
    builder.AddListeningPort("localhost:0", grpc::InsecureServerCredentials(), &port_);
    for (grpc::Service *svc : services) {
        builder.RegisterService(svc);
    }
    /* B11: gRPC 1.83 richiede che il server abbia almeno una completion queue
     * registrata e polled, anche senza servizi async (server_builder.cc:
     * "At least one of the completion queues must be frequently polled").
     * Registriamo una CQ e la polliamo in un thread dedicato: la suite non
     * deve gestire RPC async, il loop serve solo a soddisfare il requisito. */
    cq_ = builder.AddCompletionQueue();
    server_ = builder.BuildAndStart();
    if (server_) {
        cq_thread_ = std::thread([this]() {
            void *tag = nullptr;
            bool ok = false;
            while (cq_->Next(&tag, &ok)) {
                /* Nessun servizio async registrato: la CQ resta vuota. Next()
                 * ritorna false alla Shutdown della CQ e il thread esce. */
            }
        });
    } else {
        /* BuildAndStart fallisce solo per errore di configurazione (la porta 0
         * in loopback è sempre assegnabile). Guasto visibile e pulito: port()
         * resta 0 e la suite che usa il harness non prosegue su un server
         * assente. */
        port_ = 0;
        std::fprintf(stderr, "TestServer: BuildAndStart fallito\n");
    }
}

TestServer::~TestServer()
{
    Shutdown();
}

void TestServer::Shutdown()
{
    /* Il server va spento prima della CQ (canonico gRPC). Deadline nel passato:
     * interrompe subito, non attende chiamate in volo (in test sono unary
     * sincroni, mai in volo a fine suite). Idempotente: il distruttore lo
     * richiama senza effetti. */
    if (server_) {
        server_->Shutdown(std::chrono::system_clock::now());
    }
    /* La CQ va chiusa dopo il server: Next() del thread di polling ritorna false
     * e il thread esce. Gestita anche se BuildAndStart è fallito (server_ nullo:
     * la CQ era già registrata). */
    if (cq_) {
        cq_->Shutdown();
        if (cq_thread_.joinable()) {
            cq_thread_.join();
        }
        cq_.reset();
    }
    if (server_) {
        server_->Wait();
        server_ = nullptr;
    }
}

} /* namespace test */
} /* namespace geo */
