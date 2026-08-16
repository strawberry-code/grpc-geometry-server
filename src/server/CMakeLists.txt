# Target eseguibile del server (B02: src/server).
# B07 definisce il main reale: wiring del dominio `geo` (servizi, auth,
# sessioni), della porta repository (backend SQLite), dell'adapter `transport`
# e della struttura del server gRPC. L'avvio effettivo del server gRPC arriva
# con E14 (l'adapter generato che incapsula gli handler di geo_services.h) ed è
# gatediato sul link gRPC di `transport`.
#
# Il backend della porta repository è il mapping SQLite (geo::store_sqlite,
# D05+): geo_store_create(path) apre un database su file. Un consumatore linka
# un solo backend alla volta (polimorfismo a link-time, A14): qui il backend di
# produzione, il fake (geo::store_fake) resta ai test. Se l'amalgamation SQLite
# non è vendored (TARGET geo::store_sqlite assente), il configure fallisce:
# è corretto, il server di produzione non può esistere senza persistenza
# (Jidoka: niente build silenziosamente mutilata).
#
# Il link gRPC arriva transitivamente da transport (PUBLIC): quando B11
# installa gRPC, transport linka gRPC::grpc++ e il server lo eredita. Il confine
# del link gRPC è uno solo (transport): qui nessun find_package duplicato.
#
# Le dipendenze dirette del server sono due: transport (l'adapter, che porta
# geo::geo/geo::geo_contract/geo::store/grpc in PUBLIC, gli include dir inclusi)
# e geo::store_sqlite (la scelta esplicita del backend, link-time polymorphism
# A14). Il dominio geo::geo NON è linkato esplicitamente: arriva da transport
# e dal backend. Verificato sul campo: CMake deduplica libgeo.a sui due path
# (transport PUBLIC + backend PRIVATE), quindi la riga di link resta pulita,
# nessun warning "duplicate libraries" (a differenza della prima stesura, che
# linkava geo::geo e geo::geo_contract esplicitamente).

add_executable(server
  main.cpp)

target_compile_options(server PRIVATE -Wall -Wextra -Wpedantic)

target_link_libraries(server PRIVATE
  geo::store_sqlite
  transport)

# E14: il main compila l'avvio del server gRPC (grpc::ServerBuilder + i quattro
# servizi registrati) solo quando gRPC è installato. Il find_package qui sotto è
# cached e istantaneo: serve SOLO a guidare la macro GEO_HAVE_GRPC per il #ifdef
# nel main, non ad aggiungere link (il link gRPC arriva transitivamente da
# transport, confine unico dichiarato sopra). Verificato sul campo: i target
# importati creati da find_package(gRPC) nello scope di transport non sono
# visibili nello scope di server (il test `if(TARGET gRPC::grpc++)` dà FALSE),
# quindi il gate usa lo stesso find_package di test/integration (B09).
find_package(gRPC CONFIG QUIET)
if(gRPC_FOUND)
  target_compile_definitions(server PRIVATE GEO_HAVE_GRPC=1)
  # Reflection gRPC (grpcurl list/describe): il plugin proto_server_reflection
  # vive in grpc++_reflection, libreria separata da grpc++ (main.cpp la usa).
  # Il target è esposto dal config di grpc; se assente il server compila ma
  # grpcurl non vede la reflection (gap documentato, non errore di build).
  if(TARGET gRPC::grpc++_reflection)
    target_link_libraries(server PRIVATE gRPC::grpc++_reflection)
  endif()
endif()

# Variante sanitizzata (preset test-sanitized, GEO_ENABLE_SANITIZERS): il server
# linka il backend SQLite che in questa variante è compilato con ASan+UBSan
# (src/store/CMakeLists.txt applica geo_test_sanitizer_flags ai backend).
# Senza gli stessi flag di link l'eseguibile non risolve i simboli del runtime
# sanitizer (___asan_*, ___ubsan_*): errore di link verificato sul campo in B07.
# La funzione applica compile+link flags, come ai backend e ai target di test.
if(GEO_ENABLE_SANITIZERS)
  geo_test_sanitizer_flags(server)
endif()
