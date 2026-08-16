# Librerie vendored (A13): compilate con flag rilassati, senza -Werror
# (STANDARD-C.md §2.3, eccezione strutturale di B01). Sono attive solo quando
# i file sono effettivamente vendored in questa cartella. I target consumatori
# linkano queste librerie: sqlite per i mapping di D05+, unity per i unit test
# di B08.

set(GEO_SQLITE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/sqlite)
if(EXISTS ${GEO_SQLITE_DIR}/sqlite3.c AND EXISTS ${GEO_SQLITE_DIR}/sqlite3.h)
  add_library(sqlite STATIC ${GEO_SQLITE_DIR}/sqlite3.c)
  target_include_directories(sqlite PUBLIC ${GEO_SQLITE_DIR})
  target_compile_definitions(sqlite PRIVATE SQLITE_THREADSAFE=1)
  target_compile_options(sqlite PRIVATE -w)
  find_package(Threads REQUIRED)
  target_link_libraries(sqlite PUBLIC Threads::Threads m)
  message(STATUS "SQLite amalgamation vendored trovata: libreria sqlite pronta (mapping D05+)")
else()
  message(STATUS "SQLite amalgamation non ancora vendored in third_party/sqlite (A13)")
endif()

set(GEO_UNITY_DIR ${CMAKE_CURRENT_SOURCE_DIR}/unity)
if(EXISTS ${GEO_UNITY_DIR}/unity.c AND EXISTS ${GEO_UNITY_DIR}/unity.h)
  add_library(unity STATIC ${GEO_UNITY_DIR}/unity.c)
  target_include_directories(unity PUBLIC ${GEO_UNITY_DIR})
  # UNITY_INCLUDE_DOUBLE (v2.7.0): abilita i confronti double di cui i test del
  # dominio geometrico hanno bisogno (C01, C15, ...). PUBLIC: vale sia per la
  # compilazione di unity.c sia per i consumer (i test), che altrimenti vedono
  # TEST_ASSERT_EQUAL_DOUBLE disattivata. Tolazione UNITY_DOUBLE_PRECISION 1e-12
  # (relativa), default di Unity.
  target_compile_definitions(unity PUBLIC UNITY_INCLUDE_DOUBLE)
  target_compile_options(unity PRIVATE -w)
  message(STATUS "Unity vendored trovata: libreria unity pronta (unit test B08)")
else()
  message(STATUS "Unity non ancora vendored in third_party/unity (A13/A14)")
endif()
