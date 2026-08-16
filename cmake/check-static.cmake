# Esegue clang-tidy sui translation unit first-party del progetto (B10).
#
# La lista dei file viene da compile_commands.json: copre esattamente ciò che la
# build compila. Gli stub fuori dal build (es. test/unit/stub_*) e il vendored
# (third_party/) non hanno un compile command o non sono first-party, quindi non
# si analizzano: niente pattern da mantenere quando l'albero cambia (E14, ramo G).
# La configurazione dei check è in .clang-tidy alla radice (clang-tidy la scopre
# dalla directory dei sorgenti).
#
# Uso: cmake -DGEO_BUILD_DIR=<build> -DGEO_CLANG_TIDY=<bin> -P cmake/check-static.cmake
# Il target CMake `check-static` (CMakeLists.txt di radice, B10) la invoca.
if(NOT DEFINED GEO_BUILD_DIR OR NOT DEFINED GEO_CLANG_TIDY)
  message(FATAL_ERROR "GEO_BUILD_DIR e GEO_CLANG_TIDY sono obbligatori (B10)")
endif()

set(_cc "${GEO_BUILD_DIR}/compile_commands.json")
if(NOT EXISTS "${_cc}")
  message(FATAL_ERROR "compile_commands.json non trovato in ${GEO_BUILD_DIR}. "
                      "Configurare il preset con CMAKE_EXPORT_COMPILE_COMMANDS ON (B10).")
endif()

file(READ "${_cc}" _json)
string(JSON _n LENGTH "${_json}")
set(_files "")
if(_n GREATER 0)
  math(EXPR _last "${_n} - 1")
  foreach(_i RANGE 0 ${_last})
    string(JSON _f GET "${_json}" ${_i} "file")
    if(_f MATCHES "/third_party/")
      continue()
    endif()
    # Il codice generato da protoc (.pb.cc/.pb.h, e gli stub grpc .grpc.pb.cc
    # di E14) non è first-party: clang-tidy non deve analizzarlo (come per
    # third_party/). Il pattern *.pb.{cc,h} è riservato al codegen, nessun
    # file first-party lo usa.
    if(_f MATCHES "\\.pb\\.(cc|h)$")
      continue()
    endif()
    list(APPEND _files "${_f}")
  endforeach()
endif()

if(NOT _files)
  message(STATUS "check-static: nessun TU first-party in compile_commands.json")
  return()
endif()

list(LENGTH _files _nf)
message(STATUS "check-static: clang-tidy su ${_nf} TU first-party")
execute_process(
  COMMAND "${GEO_CLANG_TIDY}" -p "${GEO_BUILD_DIR}" -quiet ${_files}
  RESULT_VARIABLE _res
  OUTPUT_VARIABLE _out
  ERROR_VARIABLE _err)
if(NOT _res EQUAL 0)
  message("${_out}")
  message("${_err}")
  message(FATAL_ERROR "check-static: clang-tidy ha riportato diagnostici (exit ${_res})")
endif()
message(STATUS "check-static: clang-tidy pulito (0 diagnostici)")
