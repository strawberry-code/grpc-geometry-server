# Progetto CMake del server gRPC per geometrie 3D.
#
# Struttura definita nel nodo B03 del grafo Atlas. Questo file è lo scheletro che
# i nodi di contenuto popolano: B06 (dominio geo), B07 (transport + server),
# B08 (unit test), B09 (integration test), rami C/D/E per la logica applicativa.
# I flag strict C11 (STANDARD-C.md §2, nodo B01) sono applicati ai target
# first-party C via geo_strict_c_flags(). Le dipendenze vendored (sqlite, unity)
# e l'integrazione gRPC/protobuf si attivano quando i file e le installazioni
# arrivano (A13, B07, B08, B09, B11, E14).

cmake_minimum_required(VERSION 3.25)

project(grpc_geometry_server
  VERSION 0.1.0
  DESCRIPTION "Server gRPC C per geometrie 3D"
  LANGUAGES C CXX)

# Standard: C11 strict per il dominio, C++17 per l'adapter (A13, STANDARD-C.md §1).
# CMAKE_C_EXTENSIONS OFF produce -std=c11, non gnu11.
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Tipo di build" FORCE)
endif()

option(GEO_BUILD_TESTS "Compila i target di test" ON)
option(GEO_ENABLE_SANITIZERS "Compila i test con ASan+UBSan fatali (STANDARD-C.md §3)" OFF)

enable_testing()

# Set strict di B01 (§2) per i target first-party C, tradotto in proprietà dei
# target. I tre flag specifici di clang sono gatediati per Clang; l'equivalente
# GCC e la variante portabile sono di competenza del nodo B05 (STANDARD-C.md §2.4).
function(geo_strict_c_flags target)
  target_compile_options(${target} PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-Wall;-Wextra;-Wpedantic;-Werror>
    $<$<COMPILE_LANGUAGE:C>:-Wconversion;-Wshadow;-Wstrict-prototypes;-Wold-style-definition;-Wmissing-prototypes;-Wformat=2;-Wnull-dereference;-Wundef;-Wwrite-strings;-Wvla;-Wcast-align;-Wsign-conversion>)
  if(CMAKE_C_COMPILER_ID MATCHES "Clang")
    target_compile_options(${target} PRIVATE
      $<$<COMPILE_LANGUAGE:C>:-Wmissing-variable-declarations;-Wshorten-64-to-32;-Wunreachable-code>)
  endif()
endfunction()

# Flags sanitizer dei target di test (B01 §3): ASan+UBSan fatali.
# Su questa macchina la variante sanitizzata si compila con Apple clang di sistema
# perché l'ASan di Homebrew LLVM 18 va in deadlock all'avvio (verificato in B01).
function(geo_test_sanitizer_flags target)
  target_compile_options(${target} PRIVATE
    -O1
    -g
    -fno-omit-frame-pointer
    -fsanitize=address,undefined
    -fno-sanitize-recover=all)
  target_link_options(${target} PRIVATE -fsanitize=address,undefined)
endfunction()

# =====================================================================
# B10: pipeline di check statici.
#
# Livelli del gate (STANDARD-C.md 2, decisione B10):
#  1. Warning: i flag strict (-Werror) sono già attivi a compile-time su ogni
#     target first-party C (geo_strict_c_flags). Il livello warning del gate è
#     la build stessa: se compila, i warning sono zero.
#  2. Analisi statica: clang-tidy (set curato in .clang-tidy) sui sorgenti
#     first-party, con compile_commands.json. Target `check-tidy`.
#  3. Formattazione: .clang-format è lo standard e lo strumento (advisory), NON
#     gated: il codice first-party esistente è formattato a mano con
#     allineamenti che clang-format canonico non riproduce; un gate costerebbe
#     riformattare l'intero albero (decisione B10, 2026-08-16).
#
# Uso (preset macOS, B11):
#   cmake --build --preset macos-debug                        # gate warning (-Werror)
#   cmake --build --preset macos-debug --target check-static  # gate analisi statica
# `check-static` si esegue dopo la build (serve compile_commands.json, generato
# da CMAKE_EXPORT_COMPILE_COMMANDS sotto); lo script cmake/check-static.cmake
# deriva la lista dei TU da compile_commands.json (solo first-party).
# =====================================================================
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_program(GEO_CLANG_TIDY clang-tidy)
if(GEO_CLANG_TIDY)
  add_custom_target(check-static
    COMMAND ${CMAKE_COMMAND}
            -DGEO_BUILD_DIR=${CMAKE_BINARY_DIR}
            -DGEO_CLANG_TIDY=${GEO_CLANG_TIDY}
            -P ${CMAKE_SOURCE_DIR}/cmake/check-static.cmake
    USES_TERMINAL
    COMMENT "clang-tidy: analisi statica dei TU first-party (.clang-tidy, B10)")
else()
  message(STATUS "clang-tidy non trovato: target check-static non definito (B10)")
endif()

# B11: Homebrew clang + gRPC su macOS - rimozione dell'include SDK di ZLIB
# (fix radice). gRPC dipende da ZLIB, che su macOS find_package(ZLIB) risolve
# nell'SDK: il target ZLIB::ZLIB eredita INTERFACE_INCLUDE_DIRECTORIES pari a
# <MacOSX.sdk>/usr/include. Essendo un -isystem esplicito, quel path precede la
# directory libc++ builtin di Homebrew clang e oscura gli header C-compat di
# libc++ (<stdio.h>, <math.h>, ...), che rifiutano di compilare ("didn't find
# libc++'s <stdio.h> header"). Chiamiamo find_package(ZLIB) qui, nello scope del
# top-level: così ZLIB::ZLIB esiste qui (e i find_dependency di gRPC lo riusano
# senza ricrearlo), e possiamo rimuovere l'include dir. zlib.h resta
# raggiungibile via il path SDK implicito del compilatore, e la libreria linkata
# non cambia (resta libz dell'SDK). Guardia sul path SDK: no-op se ZLIB non
# viene dall'SDK (es. preset portabile B05).
find_package(ZLIB QUIET)
if(TARGET ZLIB::ZLIB)
  get_target_property(_geo_zlib_incdir ZLIB::ZLIB INTERFACE_INCLUDE_DIRECTORIES)
  if(_geo_zlib_incdir MATCHES "MacOSX[^;]*/usr/include$")
    set_target_properties(ZLIB::ZLIB PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "")
  endif()
  unset(_geo_zlib_incdir)
endif()

add_subdirectory(third_party)
add_subdirectory(src/geo)
add_subdirectory(src/store)
add_subdirectory(src/transport)
add_subdirectory(src/server)
if(GEO_BUILD_TESTS)
  add_subdirectory(test/unit)
  add_subdirectory(test/integration)
endif()

