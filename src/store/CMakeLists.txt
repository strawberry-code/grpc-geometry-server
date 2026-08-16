# Target porta repository in C (B02: src/store; ramo D).
#
# D01 definisce la porta come interfaccia header-only (geo_store.h): tipi e
# firme in C puro, indipendenti da SQLite (A13). Il target `store` è quindi
# INTERFACE: distribuisce solo gli header e non compila sorgenti.
#
# I backend che implementano la porta sono librerie statiche distinte fornite
# dal ramo D:
#   - geo_store_fake.c    -> fake in memoria (D03), per i test veloci;
#   - geo_store_sqlite.c  -> mapping SQLite (D05+), linka la libreria vendored
#                            `sqlite` di third_party/CMakeLists.txt.
# Ogni backend definisce tutte le funzioni dichiarate in geo_store.h, incluso
# geo_store_create: due backend non possono stare nella stessa libreria (a
# regime produrrebbero simboli duplicati al link) e un consumatore linka un
# solo backend. Questa separazione è voluta: la scelta dell'implementazione è
# esplicita, mai un dettaglio del linker (link-time polymorphism, A14).
#
# Il placeholder di B03 (store_placeholder.c) è rimosso: il suo contratto era
# "mantiene il target compilabile finché D01 definisce la porta", e la porta
# ora esiste.
#
# Dipendenza: la porta consuma i tipi di dominio (geo_common, geo_points,
# geo_figures), quindi geo::store aggrega geo::geo (alias namespaced di B06).
# I flag strict C11 (STANDARD-C.md §2) si applicano ai sorgenti dei backend,
# non a questa interfaccia (non compila nulla).

add_library(store INTERFACE)
add_library(geo::store ALIAS store)

target_include_directories(store INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(store INTERFACE geo::geo)

# Backend fake in memoria (D03): implementa tutte le firme di geo_store.h e
# serve i test veloci del contratto repository (D02/D14). Come ogni backend
# definisce geo_store_create: un consumatore linka un solo backend alla volta
# (polimorfismo a link-time, A14). Consuma i tipi di dominio (geo::geo) e i
# flag strict C11 di B01; nella variante sanitizzata si compila con ASan+UBSan
# come i test, così il sanitizer copre anche gli accessi interni del fake.
add_library(geo_store_fake STATIC geo_store_fake.c)
add_library(geo::store_fake ALIAS geo_store_fake)
target_include_directories(geo_store_fake PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(geo_store_fake PRIVATE geo::geo)
geo_strict_c_flags(geo_store_fake)
if(GEO_ENABLE_SANITIZERS)
  geo_test_sanitizer_flags(geo_store_fake)
endif()

# Backend mapping SQLite (D05): implementa tutte le firme di geo_store.h con
# l'amalgamation vendored (A13). È abilitato solo quando la libreria `sqlite`
# esiste, cioè quando third_party/sqlite contiene i file dell'amalgamation
# (gate in third_party/CMakeLists.txt). Consuma i tipi di dominio (geo::geo),
# i flag strict C11 di B01 e, nella variante sanitizzata, ASan+UBSan come il
# fake: il sanitizer copre anche gli accessi interni del mapping.
if(TARGET sqlite)
  add_library(geo_store_sqlite STATIC geo_store_sqlite.c)
  add_library(geo::store_sqlite ALIAS geo_store_sqlite)
  target_include_directories(geo_store_sqlite PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(geo_store_sqlite PRIVATE geo::geo sqlite)
  geo_strict_c_flags(geo_store_sqlite)
  if(GEO_ENABLE_SANITIZERS)
    geo_test_sanitizer_flags(geo_store_sqlite)
  endif()
else()
  message(STATUS "Backend SQLite (D05) non compilato: amalgamation non vendored in third_party/sqlite (A13)")
endif()
