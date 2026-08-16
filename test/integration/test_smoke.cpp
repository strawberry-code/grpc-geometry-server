/*
 * test_smoke.cpp — integration test dimostrativo (B09).
 *
 * Prova l'infrastruttura del target integration test, non un flusso di dominio:
 * avvia il server locale in-process (integration_harness.h), costruisce un
 * canale su localhost e verifica che il confine gRPC sia vivo (stato READY del
 * canale entro il deadline). Nessun servizio registrato, nessun codegen: è la
 * prova che il target compila, si collega a un server locale e si ferma pulito.
 *
 * I flussi reali (F05 registrazione, F07 login/token, F13 flusso geometrico)
 * aggiungono le loro suite in test/integration/CMakeLists.txt con
 * geo_add_integration_test(), registrano i servizi generati da E14 e usano lo
 * stesso schema:
 *
 *   1. geo::test::TestServer server(servizi...);   // server locale una volta per suite
 *   2. auto channel = geo::test::MakeChannel(server.port());
 *   3. le RPC come client gRPC sul canale (SetBearerToken per le protette);
 *   4. il distruttore del harness ferma il server (RAII).
 */

#include "integration_harness.h"

#include <grpcpp/grpcpp.h>

#include <chrono>
#include <cstdio>

int main()
{
    geo::test::TestServer server;

    const int port = server.port();
    if (port <= 0) {
        std::fprintf(stderr, "integration smoke: server in-process non in ascolto (porta %d)\n", port);
        return 1;
    }

    auto channel = geo::test::MakeChannel(port);

    /* Connessione reale su loopback (TCP/HTTP2): il canale deve raggiungere
     * READY entro il deadline. È il confine gRPC vero, senza servizi. */
    const auto deadline = std::chrono::system_clock::now() + std::chrono::seconds(5);
    grpc_connectivity_state state = channel->GetState(true);
    while (state != GRPC_CHANNEL_READY && std::chrono::system_clock::now() < deadline) {
        channel->WaitForStateChange(state, deadline);
        state = channel->GetState(false);
    }
    if (state != GRPC_CHANNEL_READY) {
        std::fprintf(stderr, "integration smoke: canale non READY entro il deadline (stato %d)\n", (int)state);
        return 1;
    }

    std::puts("integration smoke ok: canale READY su localhost, server fermato pulito");
    return 0;
}
