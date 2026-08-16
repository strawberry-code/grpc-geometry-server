/*
 * integration_harness.h — harness degli integration test (B09).
 *
 * Fornisce un server gRPC in-process su localhost a porta effimera e la
 * fabbrica di canali: il runner di ogni suite integration (F05-F14) avvia il
 * server una volta per suite (A14), ci si collega con un canale reale
 * (TCP/HTTP2 su loopback) e i test invocano le RPC come client.
 *
 * Perché in-process e non un sottoprocesso del binario `server`:
 *   - il confine gRPC reale (codegen, adapter, status sul filo) è esercitato
 *     comunque: canale e server parlano su localhost (A14, livello 3);
 *   - nessuna gestione di processo (fork, readiness, segnali): il test è
 *     deterministico e rientra nel budget di A14 (boot ammortizzato < 1s);
 *   - non dipende dal binario `server` (B07): il target integration resta
 *     compilabile anche prima che il processo reale esista, e i nodi F
 *     registrano i servizi generati da E14 senza aspettare il main.
 * Il lifecycle del processo `server` (bind, segnali, wiring nel main) è di
 * B07/B12, non di questa harness. Se un flusso F deve provare il processo
 * reale, il canale è lo stesso: MakeChannel(porta) funziona per qualunque
 * server in ascolto su localhost, in-process o esterno.
 *
 * Il canale è plaintext (InsecureChannelCredentials): A13 autorizza il
 * localhost in chiaro, il TLS resta fuori MVP.
 */

#ifndef GEO_TEST_INTEGRATION_HARNESS_H
#define GEO_TEST_INTEGRATION_HARNESS_H

#include <grpcpp/grpcpp.h>

#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace geo {
namespace test {

/*
 * Server gRPC in-process per gli integration test.
 *
 * Nel costruttore registra i servizi indicati (puntatori non posseduti: il
 * fixture della suite li tiene in vita per tutta la durata del test) e avvia
 * il server su localhost:porta effimera. Se BuildAndStart fallisce (solo per
 * errore di configurazione: la porta 0 in loopback è sempre assegnabile),
 * port() vale 0 e il test che usa il harness fallisce in modo pulito.
 *
 * Uso (schema di ogni suite integration, A14):
 *
 *   geo::test::TestServer server;            // o con i servizi generati da E14
 *   auto channel = geo::test::MakeChannel(server.port());
 *   ... RPC come client gRPC sul canale ...
 *   // il distruttore ferma il server (RAII); Shutdown() è idempotente.
 */
class TestServer {
public:
    explicit TestServer(std::vector<grpc::Service *> services = {});
    ~TestServer();

    TestServer(const TestServer &) = delete;
    TestServer &operator=(const TestServer &) = delete;

    /* Porta effimera assegnata dal sistema; 0 se il server non è partito. */
    int port() const { return port_; }

    /* Chiude il server. Idempotente; richiamato anche dal distruttore. */
    void Shutdown();

private:
    std::unique_ptr<grpc::Server> server_;
    /* Completion queue del server (B11). gRPC 1.83 richiede che il server abbia
     * almeno una CQ registrata e polled anche senza servizi async ("At least one
     * of the completion queues must be frequently polled" in BuildAndStart). Il
     * thread cq_thread_ la polla; Shutdown la chiude e fa uscire il thread. */
    std::unique_ptr<grpc::ServerCompletionQueue> cq_;
    std::thread cq_thread_;
    int port_ = 0;
};

/* Canale plaintext verso il server su localhost:porta (A13, TLS fuori MVP).
 * Vale per il server in-process e per un server esterno già in ascolto. */
inline std::shared_ptr<grpc::Channel> MakeChannel(int port)
{
    return grpc::CreateChannel("localhost:" + std::to_string(port),
                               grpc::InsecureChannelCredentials());
}

/* Inietta il token Bearer nei metadata della chiamata (E10: header
 * `authorization: Bearer <token>`). Lo usano i flussi protetti (F09, F11). */
inline void SetBearerToken(grpc::ClientContext &ctx, const std::string &token)
{
    ctx.AddMetadata("authorization", "Bearer " + token);
}

} /* namespace test */
} /* namespace geo */

#endif /* GEO_TEST_INTEGRATION_HARNESS_H */
