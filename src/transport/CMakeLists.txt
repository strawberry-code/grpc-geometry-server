# Target adapter di trasporto C++17 (B02: src/transport), che collega il dominio
# C alla API gRPC C++ (A13).
# B07: l'adapter reale. Il target compila geo_services.cpp (superficie E10 e
# wiring degli handler, rami C/E/F), linka il dominio (geo::geo), il contratto
# (geo::geo_contract, i mirror C del ramo E) e la porta repository (geo::store).
# Il link gRPC è gatediato: oggi gRPC non è installato (brew install grpc è di
# B11), quindi il target resta definito e compila lo scheletro senza il link
# gRPC effettivo. Quando B11 installa gRPC, find_package(gRPC CONFIG QUIET)
# trova la libreria e target_link_libraries(transport PUBLIC gRPC::grpc++) si
# attiva qui sotto, senza toccare nient'altro: la stessa guardia di
# test/integration/CMakeLists.txt (B09). La policy warning C++ è di B07
# (STANDARD-C.md §2.3): qui la baseline -Wall -Wextra -Wpedantic.
#
# transport_placeholder.cpp (B03) esce dal build: era lo scheletro che teneva il
# target compilabile finché B07 non definiva l'adapter reale. Il file resta su
# disco come scaffolding (pattern D02/D03).

add_library(transport STATIC
  geo_services.cpp)

target_compile_options(transport PRIVATE -Wall -Wextra -Wpedantic)

# Link del dominio e del contratto. PUBLIC: gli include dir (src/geo, src/store,
# src/transport) e il link transitivo si propagano ai consumatori (server,
# integration test). geo::geo porta anche OpenSSL::Crypto (auth F04, PUBLIC);
# geo::store è INTERFACE (porta header-only, D01).
target_link_libraries(transport PUBLIC geo::geo geo::geo_contract geo::store)

# Include dir PUBLIC di src/transport: espone geo_services.h (E10), il contratto
# della superficie degli handler, ai consumatori del target adapter. Senza questo
# un consumer dovrebbe dichiarare src/transport a mano (come faceva unit_geo_flow
# in F13/F14): il target espone la propria superficie.
target_include_directories(transport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# Link gRPC gatediato (A13/B11): si attiva solo quando gRPC è installato. Nel
# blocco gRPC_FOUND (E14) vive il codegen protobuf: gli stub (message e servizi
# gRPC) generati dai 5 .proto di proto/geometry/v1 (root di import proto/), la
# libreria geo_contract_proto che li compila isolata dal strict set (il codegen
# non è first-party, B01 §2.3, stesso pattern di contract_proto_gen in E13), e
# l'adapter geo_services_grpc.cpp che incapsula gli handler di geo_services.h
# (E10) nelle classi Service generate, con le guardie F10/F12 e il mapping E12.
find_package(gRPC CONFIG QUIET)
if(gRPC_FOUND)
  message(STATUS "gRPC ${gRPC_VERSION} trovato: target transport linka gRPC::grpc++ (B07/B11)")

  # ---- Codegen protobuf + stub gRPC (E14) ----
  # find_package(Protobuf) è idempotente (cached): qui serve nel scope di
  # src/transport per protobuf_generate e protobuf::libprotobuf. La stessa
  # libreria è trovata da test/unit (E13) in un scope diverso.
  find_package(Protobuf CONFIG REQUIRED)

  set(_e14_proto_dir ${CMAKE_SOURCE_DIR}/proto)
  set(_e14_proto_srcs
    ${_e14_proto_dir}/geometry/v1/common.proto
    ${_e14_proto_dir}/geometry/v1/auth.proto
    ${_e14_proto_dir}/geometry/v1/points.proto
    ${_e14_proto_dir}/geometry/v1/figures.proto
    ${_e14_proto_dir}/geometry/v1/geometry.proto)

  # Libreria del codegen (E14): compila i .pb.cc e i .grpc.pb.cc generati da
  # protoc/grpc_cpp_plugin in un target separato con flag non-strict (il codice
  # generato non è first-party e -Werror non è il gate giusto, B01 §2.3). Espone
  # in PUBLIC la directory degli artefatti generati (SYSTEM: gli header generati
  # sono include di sistema per i consumatori first-party, che non devono
  # ereditare i warning del codegen) e linka protobuf::libprotobuf e
  # gRPC::grpc++ così i consumatori (transport, server, integration test)
  # ricevono il protobuf e il codice generato transitivamente.
  add_library(geo_contract_proto STATIC)
  add_library(geo::geo_contract_proto ALIAS geo_contract_proto)
  target_link_libraries(geo_contract_proto PUBLIC protobuf::libprotobuf gRPC::grpc++)
  target_include_directories(geo_contract_proto SYSTEM PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
  protobuf_generate(
    TARGET geo_contract_proto
    IMPORT_DIRS ${_e14_proto_dir}
    PROTOS ${_e14_proto_srcs})
  protobuf_generate(
    TARGET geo_contract_proto
    LANGUAGE grpc
    GENERATE_EXTENSIONS .grpc.pb.h .grpc.pb.cc
    PLUGIN "protoc-gen-grpc=$<TARGET_FILE:gRPC::grpc_cpp_plugin>"
    IMPORT_DIRS ${_e14_proto_dir}
    PROTOS ${_e14_proto_srcs})

  # Adapter dei servizi gRPC (E14): le classi geo::svc::*Service (definite in
  # geo_services_grpc.{h,cpp}) che incapsulano gli handler di geo_services.h con
  # le guardie F10/F12 e il mapping E12. È first-party C++: compila nel target
  # transport con la baseline -Wall -Wextra -Wpedantic. Gli header generati
  # arrivano SYSTEM via geo::geo_contract_proto (INTERFACE_SYSTEM_INCLUDE_DIRECTORIES);
  # gli include di protobuf::libprotobuf sono marcati SYSTEM esplicitamente come
  # in E13, così i warning dal codegen e dalla libreria non inquinano la build.
  target_sources(transport PRIVATE geo_services_grpc.cpp)
  target_link_libraries(transport PUBLIC geo::geo_contract_proto)
  get_target_property(_e14_proto_inc protobuf::libprotobuf INTERFACE_INCLUDE_DIRECTORIES)
  if(_e14_proto_inc)
    target_include_directories(transport SYSTEM PRIVATE ${_e14_proto_inc})
  endif()

else()
  message(STATUS "gRPC non trovato (brew install grpc in B11): target transport senza link gRPC (B07)")
endif()

# Target adapter contratto gRPC in C (E03, E05, E07, E09): geo_contract_coords_to_point,
# geo_contract_figure_apply, gli adapter colori geo_contract_set_figure_color/
# set_face_color e gli adapter credenziali geo_contract_register/geo_contract_login,
# i mirror C di Coordinates (points.proto), di Figure/Face/Color (figures.proto,
# common.proto), di RegisterRequest/LoginRequest (auth.proto, package geometry.v1)
# -> dominio geo. Il protobuf non è ancora compilabile (installazione a B11,
# generazione a E14): gli adapter lavorano sui mirror C in geo_contract_coords.h,
# geo_contract_figures.h, geo_contract_colors.h e geo_contract_auth.h, che restano
# il contratto eseguibile del livello unit (A14) anche dopo l'arrivo del codegen.
# Il dominio si consuma via geo::geo; geo::store fornisce la porta repository che
# geo_contract_auth.h include (record utente e handle, A10). Entrambi PUBLIC: gli
# include dir si propagano ai consumatori. Flag strict C11 di B01 come tutto il
# first-party C.
#
# geo_contract_status.c (E11/E12): mapping errore di dominio -> status gRPC +
# messaggio sicuro (tabella A07, collasso A09). In RED (E11) è uno stub che fa
# fallire la suite contract_status; E12 lo implementa in place (pattern
# geo_auth.c/geo_session.c del ramo F). Dipende solo da geo_common.h, nessun
# legame con geo::store.
add_library(geo_contract STATIC
  geo_contract_coords.c
  geo_contract_colors.c
  geo_contract_figures.c
  geo_contract_auth.c
  geo_contract_status.c)

add_library(geo::geo_contract ALIAS geo_contract)

target_include_directories(geo_contract PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(geo_contract PUBLIC geo::geo geo::store)

geo_strict_c_flags(geo_contract)
