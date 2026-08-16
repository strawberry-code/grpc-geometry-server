# Target integration test C++17 gRPC contro un server locale (B02: test/integration).
#
# B09 definisce qui i target reali, la struttura e l'harness (integration_harness)
# che i flussi F usano per avviare il server locale una volta per suite (A14).
# Attivo solo quando gRPC è installato: find_package(gRPC CONFIG QUIET) è il gate.
# Oggi grpc non è installato (brew install grpc è di B11): questo file resta
# definito ma ritorna subito, e i target non entrano nel grafo di build. Quando
# B11 installa gRPC, la stessa definizione si attiva senza toccare nulla qui.

find_package(gRPC CONFIG QUIET)
if(NOT gRPC_FOUND)
  message(STATUS "gRPC non trovato (brew install grpc in B11): integration test disattivati (B09)")
  return()
endif()
message(STATUS "gRPC ${gRPC_VERSION} trovato: target integration test definiti (B09)")

# Libreria harness: server gRPC in-process su porta effimera + fabbrica canali
# (integration_harness.h/.cpp). Pubblica gRPC::grpc++ così i consumatori vedono
# gli header. Le suite integration (F05-F14) la linkano.
add_library(integration_harness STATIC integration_harness.cpp)
target_compile_options(integration_harness PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(integration_harness PUBLIC gRPC::grpc++)
if(GEO_ENABLE_SANITIZERS)
  geo_test_sanitizer_flags(integration_harness)
endif()

# Aggiunge una suite integration: eseguibile autonomo (un runner per suite) che
# usa l'harness, registrato in ctest con l'etichetta "integration" (A14). I flag
# warning C++ sono la baseline -Wall -Wextra -Wpedantic (la policy completa del
# C++ dell'adapter è di B07, STANDARD-C.md §2.3). La variante sanitizzata
# (GEO_ENABLE_SANITIZERS, preset test-sanitized) applica ASan+UBSan fatali con
# Apple clang di sistema (B01 §3.1).
function(geo_add_integration_test name)
  cmake_parse_arguments(GIT "" "" "SOURCES" ${ARGN})
  add_executable(${name} ${GIT_SOURCES})
  target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
  target_link_libraries(${name} PRIVATE integration_harness)
  if(GEO_ENABLE_SANITIZERS)
    geo_test_sanitizer_flags(${name})
  endif()
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES
    LABELS "integration"
    TIMEOUT 180) # Guardia anti-hang; budget A14: suite <30s in dev, <2min sanitized.
endfunction()

# Suite dimostrativa (B09): smoke di connettività del confine gRPC, senza flussi
# di dominio. I flussi end-to-end (F05 registrazione, F07 login/token, F13 flusso
# geometrico) aggiungono le loro suite qui con geo_add_integration_test(), man
# mano che E14 genera i servizi e i nodi F implementano gli handler.
geo_add_integration_test(integration_smoke SOURCES test_smoke.cpp)

# Suite E14: flusso F-F end-to-end su RPC gRPC reali. È la trasposizione del
# flusso geometrico unit di F13 (che rimanda qui quando il codegen arriva) al
# confine gRPC vero: registrazione -> login -> token -> cubo unitario (area 6,
# volume 1) -> colori (precedenza A08) -> guardie F10 (UNAUTHENTICATED) e F12
# (NOT_FOUND anti-enumerazione) -> errori di dominio mappati (ALREADY_EXISTS,
# FAILED_PRECONDITION, rimozione protetta A04). Linka transport (l'adapter
# geo::svc::*Service e il codegen geo::geo_contract_proto transitivamente) e il
# backend fake della porta repository (geo_store_create, D03): il confine in
# prova è gRPC, la persistenza resta in memoria e deterministica (stesso pattern
# del livello unit).
geo_add_integration_test(integration_geo_flow SOURCES test_geo_flow.cpp)
target_link_libraries(integration_geo_flow PRIVATE transport geo::store_fake)

# Nota per B12: le suite integration si eseguono isolate con
#   ctest --preset macos-debug -L integration
# e insieme al resto con ctest senza filtro. I budget temporali di A14
# (<30s dev, <2min sanitized) li verifica B12 sul runner.
