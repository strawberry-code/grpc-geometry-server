# Target unit test in C con Unity vendored (B02: test/unit, A14 livello unit).
# B03: scheletro. B08: definizione dei target reali e dell'helper riusabile.
#
# Pattern per aggiungere una suite Unity (C11, vedi test_demo.c per l'esempio):
#
#   geo_add_unit_test(<nome_suite> SOURCES <file1.c> ... [LABEL <etichetta>])
#
# Ogni suite è un eseguibile autonomo (un runner per suite): il main() del file
# chiama UNITY_BEGIN(), RUN_TEST(...) per ogni test e UNITY_END(). La suite
# viene registrata in ctest con l'etichetta del livello logico di A14: "unit"
# per il dominio puro, "contract" per il contratto repository contro il fake
# (D02+D03). Il runner della suite è il main() stesso: nessun generatore
# esterno (il generate_test_runner di Ruby non serve, i test sono pochi e
# espliciti).
#
# I flag strict C11 di STANDARD-C.md §2 valgono anche per i test (first-party,
# §2.3). La variante sanitizzata si attiva con GEO_ENABLE_SANITIZERS (preset
# test-sanitized) e si compila con Apple clang di sistema perché l'ASan di
# Homebrew LLVM va in deadlock su questa macchina (B01 §3.1). Il sanitizer è
# parte del "fatto" della coppia test+implementazione (A14).

if(NOT TARGET unity)
  message(STATUS "Unity non disponibile (third_party/unity): target unit test disattivati (B08/A14)")
  return()
endif()

function(geo_add_unit_test name)
  cmake_parse_arguments(GUT "" "LABEL" "SOURCES" ${ARGN})
  if(NOT GUT_LABEL)
    set(GUT_LABEL "unit")
  endif()

  add_executable(${name} ${GUT_SOURCES})
  # Il dominio si consuma via l'alias namespaced geo::geo (contratto di B06),
  # oltre a unity (framework vendored). geo::geo risolve alla lib geo.
  target_link_libraries(${name} PRIVATE unity geo::geo)
  geo_strict_c_flags(${name})
  if(GEO_ENABLE_SANITIZERS)
    geo_test_sanitizer_flags(${name})
  endif()

  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES
    LABELS "${GUT_LABEL}"
    TIMEOUT 60) # Guardia anti-hang; il budget temporale di A14 lo verifica B12.
endfunction()

# Suite C01: validazione delle coordinate finite del punto 3D (prima coppia TDD
# del ramo C: C01 test, C02 implementazione). Sostituisce la suite dimostrativa
# di B08 (test_demo.c), che provava la sola infrastruttura contro il placeholder
# geo_point_zero: ora la stessa infrastruttura è provata dal dominio reale.
geo_add_unit_test(unit_point_coord SOURCES test_point_coord.c)

# Suite E02/E03: contratto coordinate (coppia TDD chiusa). Verifica lo schema
# coordinate al confine: accettazione di coordinate finite (incluse le fasce
# limite 1e100), rifiuto di NaN/±Inf su ogni asse, rifiuto delle coordinate
# mancanti sul filo (present == 0, message field proto3) e mapping nel dominio
# (geo_point) via geo_contract_coords_to_point. L'adapter è implementato in
# src/transport/geo_contract_coords.c (target geo::geo_contract, E03); il mirror
# C del messaggio vive in src/transport/geo_contract_coords.h. Lo stub in
# stub_contract_coords.c è uscito dal build e resta su disco come scaffolding di
# test (pattern D02/D03). Il protobuf non è ancora compilabile (protoc non
# installato, installazione a B11, generazione a E14).
geo_add_unit_test(contract_coords SOURCES test_contract_coords.c LABEL contract)
target_link_libraries(contract_coords PRIVATE geo::geo_contract)

# Suite E04/E05: contratto figure (coppia TDD chiusa). Verifica lo schema figure
# al confine: accettazione di una figura valida (id presente, label non vuota,
# facce con vertex_ids che referenziano punti esistenti, colori opzionali)
# materializzata nel dominio (creazione figura e aggiunta faccia coerenti con
# geo_figures, C10/C12, colori C20), rifiuto di label non valida, figura senza
# id, faccia con vertici inesistenti o degenere, colore fuori [0,255]
# all'adapter (A08), cap superati e payload NULL. Il protobuf non è ancora
# compilabile (protoc non installato, installazione a B11, generazione a E14):
# la suite lavora sul mirror C dei messaggi (src/transport/geo_contract_figures.h).
# L'adapter è implementato in src/transport/geo_contract_figures.c (target
# geo::geo_contract, E05); lo stub in stub_contract_figures.c è uscito dal build
# e resta su disco come scaffolding di test (pattern D02/D03).
geo_add_unit_test(contract_figures SOURCES test_contract_figures.c LABEL contract)
target_link_libraries(contract_figures PRIVATE geo::geo_contract)

# Suite E06/E07: contratto colori (coppia GREEN di E06/E07). Verifica lo schema
# colore al confine: accettazione di un Color valido (canali [0,255] mappati in
# geo_color, presente-nero {0,0,0} distinto da assente) applicato come colore di
# figura (UC-14) e come override di faccia (UC-15), la precedenza eff(fig,f) di
# A08 sui dati persistiti dopo l'applicazione dell'adapter, rifiuti di canale
# fuori range (A08), payload NULL e delega NOT_FOUND a C20. Il protobuf non è
# ancora compilabile (protoc non installato, installazione a B11, generazione a
# E14): la suite lavora sul mirror C del messaggio (src/transport/geo_contract_colors.h,
# che riusa geo_contract_color di src/transport/geo_contract_figures.h: da qui il
# link a geo::geo_contract, che fornisce l'include dir di src/transport) contro
# gli adapter implementati da E07 in src/transport/geo_contract_colors.c. Lo
# stub in stub_contract_colors.c è uscito dal build e resta su disco come
# scaffolding di test (pattern D02/D03).
geo_add_unit_test(contract_colors SOURCES test_contract_colors.c LABEL contract)
target_link_libraries(contract_colors PRIVATE geo::geo_contract)

# Suite E08/E09: contratto credenziali (coppia RED/GREEN chiusa). Verifica lo
# schema credenziali al confine: accettazione di username valida (3-32
# [a-z0-9_.-]) e password valida (8-128 byte, ogni byte ammesso) su register e
# login, rifiuto di username/password fuori schema e payload NULL, e il mapping
# nel layer auth (registrazione duplicata -> GEO_ERR_CONFLICT, il confine lo
# mappa su ALREADY_EXISTS; login con credenziali non valide -> GEO_ERR_NOT_FOUND
# uniforme, il confine lo mappa su UNAUTHENTICATED, anti-enumerazione A10). Il
# protobuf non è ancora compilabile (protoc non installato, installazione a B11,
# generazione a E14): la suite lavora sul mirror C dei messaggi
# (src/transport/geo_contract_auth.h) contro gli adapter implementati da E09 in
# src/transport/geo_contract_auth.c (target geo::geo_contract, E09). Lo stub in
# stub_contract_auth.c è uscito dal build e resta su disco come scaffolding di
# test (pattern D02/D03).
geo_add_unit_test(contract_auth SOURCES test_contract_auth.c LABEL contract)
target_link_libraries(contract_auth PRIVATE geo::store geo::store_fake geo::geo_contract)

# Suite E11/E12: mapping errore di dominio -> status gRPC (coppia RED di E12).
# Verifica la tabella di mapping di A07 (ogni geo_status -> status gRPC atteso e
# messaggio sicuro), il collasso anti-enumerazione di A09 (GEO_ERR_FOREIGN_OWNER
# identico a GEO_ERR_NOT_FOUND, byte per byte) e la politica dei messaggi sicuri
# (stringhe fisse da allowlist, senza dettagli interni, A07/UC-19). Lo status
# gRPC è espresso nel mirror geo_grpc_status (src/transport/geo_contract_status.h)
# con i valori numerici del canone google/rpc/code.proto, così il livello unit
# resta testabile senza protoc (E14). Con lo stub di E11
# (geo_contract_status_to_grpc che restituisce sempre INVALID_ARGUMENT con
# messaggio "stub") fallisce per asserzione sui test della tabella, sul collasso
# e sull'allowlist: E12 implementa la tabella per portare la suite a verde.
geo_add_unit_test(contract_status SOURCES test_contract_status.c LABEL contract)
target_link_libraries(contract_status PRIVATE geo::geo_contract)

# Suite C03: creazione del punto come risorsa del servizio (coppia RED di C04).
# Verifica id assegnato, coordinare copiate, owner registrato, punto persistito
# (geo_points_get) e rifiuto di coordinate non finite e payload NULL. Con lo
# stub di C03 fallisce per asserzione su id non assegnato e punto non
# persistito: C04 implementa l'assegnazione id e la registrazione.
geo_add_unit_test(unit_points_create SOURCES test_points_create.c)

# Suite C05: spostamento del punto come risorsa del servizio (coppia RED di C06).
# Verifica l'aggiornamento in place delle coordinate (A04: id e owner preservati,
# geo_points_get ritrova le nuove, nessun side effect sugli altri punti), il
# rifiuto di coordinate non finite (A06/M1.1, stato invariato per X3), dell'id
# inesistente (A07/P1.1, GEO_ERR_NOT_FOUND) e di un punto di un altro utente
# (A09, GEO_ERR_FOREIGN_OWNER nel dominio, collassato su NOT_FOUND al confine),
# più l'ordine anti-enumerazione (A09/M4.3: ownership prima della validazione).
# Con lo stub di C05 (geo_points_move che restituisce sempre GEO_ERR_INVALID_ARG)
# fallisce per asserzione sui test di accettazione e su quelli che esigono
# NOT_FOUND/FOREIGN_OWNER: C06 implementa la logica.
geo_add_unit_test(unit_points_move SOURCES test_points_move.c)

# Suite C07: rimozione del punto come risorsa del servizio (coppia RED di C08).
# Verifica la rimozione di un punto non referenziato (GEO_OK e l'id non più
# ritrovabile, geo_points_get -> GEO_ERR_NOT_FOUND, con gli altri punti intatti),
# il rifiuto di un punto referenziato da una faccia (A04: rimozione protetta,
# senza effetti collaterali sul punto e sulle figure), il rifiuto di un id
# inesistente (GEO_ERR_NOT_FOUND, A07: mutazione per id) e dei payload NULL
# (servizio punti e servizio figure). Con lo stub di C07 (geo_points_delete che
# restituisce sempre GEO_ERR_INVALID_ARG) fallisce per asserzione sui test di
# accettazione e su quello che esige GEO_ERR_NOT_FOUND: C08 implementa la logica.
geo_add_unit_test(unit_points_delete SOURCES test_points_delete.c)

# Suite C09: creazione della figura come risorsa del servizio (coppia RED di
# C10). Verifica id assegnato, metadati (label) copiati, owner registrato,
# figura persistita (geo_figures_get) e rifiuto di metadati non validi e
# payload NULL. Con lo stub di C09 fallisce per asserzione su id non assegnato
# e figura non persistita: C10 implementa l'assegnazione id e la registrazione.
geo_add_unit_test(unit_figures_create SOURCES test_figures_create.c)

# Suite C11: aggiunta di una faccia orientata a una figura (coppia RED di C12).
# Verifica l'accettazione di una faccia con vertici validi esistenti (con
# ordine preservato e persistita nella figura via geo_figures_get), il rifiuto
# di riferimenti a punti inesistenti (UC-08), di facce degeneri (meno di 3
# vertici, vertici duplicati o collineari per A03/A06, troppi vertici), di
# punti di owner diverso da quello della figura (A09), del superamento di
# GEO_FACES_PER_FIGURE_MAX e di payload NULL/figura inesistente. Con lo stub
# di C11 fallisce per asserzione sui test di accettazione e persistenza: C12
# implementa la logica.
geo_add_unit_test(unit_faces_add SOURCES test_faces_add.c)

# Suite C13: validazione topologica di una figura (coppia RED di C14). Verifica
# che un solido chiuso e orientato (cubo, tetraedro) sia valido con classe
# SOLID e che una figura piana aperta (triangolo) sia valida con classe
# PLANAR_OPEN; rifiuta con GEO_ERR_TOPOLOGY il bordo aperto su mesh non planare
# (cubo senza una faccia), lo spigolo non-manifold e l'orientamento incoerente;
# rifiuta con GEO_ERR_DEGENERATE la figura vuota, la faccia collineare e i
# vertici coincidenti (fan triangle di area zero oltre il primo, che add_face
# non valida); rifiuta payload NULL e figura inesistente. Con lo stub di C13
# fallisce per asserzione sui test di accettazione e su quelli che esigono i
# codici specifici: C14 implementa la logica.
geo_add_unit_test(unit_topology SOURCES test_topology.c)

# Suite C15: calcolo del volume di una figura (coppia RED di C16). Verifica i
# solidi di volume noto del catalogo A03: cubo unitario (V=1), cubo di spigolo 2
# (V=8), tetraedro retto unitario (V=1/6); l'invarianza per rotazione+traslazione
# e per scala (A06); il rifiuto con GEO_ERR_VOLUME_NOT_COMPUTABLE del triangolo
# (figura piana aperta, A05/A07) e con GEO_ERR_DEGENERATE/GEO_ERR_TOPOLOGY delle
# figure vuote, con facce degeneri o topologicamente invalide (propagati dalla
# validazione topologica); il valore assoluto per un solido a orientamento
# interno coerente (A03/A05). Confronto in tolleranza atol=rtol=1e-12 (A06).
# Con lo stub di C15 (geo_figures_measure_volume che restituisce sempre
# GEO_ERR_INVALID_ARG) fallisce per asserzione sui test di accettazione e su
# quelli che esigono i codici specifici: C16 implementa la logica in place.
geo_add_unit_test(unit_volume SOURCES test_volume.c)

# Suite C17: calcolo dell'area di una figura (coppia RED di C18). Verifica le
# figure di area nota del catalogo A03: cubo unitario (A=6), cubo di spigolo 2
# (A=24), tetraedro retto unitario (A=(3+sqrt(3))/2), triangolo unitario
# (A=1/2); il quad non complanare triangolato a ventaglio dal primo vertice
# (area della superficie triangolata, A03/A05); l'invarianza per
# rotazione+traslazione e per scala (A06); il rifiuto con GEO_ERR_DEGENERATE
# delle figure vuote e con facce degeneri, con GEO_ERR_TOPOLOGY delle figure
# topologicamente invalide (propagati dalla validazione topologica) e con
# GEO_ERR_INVALID_ARG di figura inesistente e payload NULL. Confronto in
# tolleranza atol=rtol=1e-12 (A06). Con lo stub di C17
# (geo_figures_measure_area che restituisce sempre GEO_ERR_INVALID_ARG)
# fallisce per asserzione sui test di accettazione e su quelli che esigono i
# codici specifici: C18 implementa la logica in place.
geo_add_unit_test(unit_area SOURCES test_area.c)

# Suite C19: precedenza dei colori di figura e faccia (coppia RED di C20).
# Verifica l'assegnazione del colore di figura (UC-14) come default per le
# facce, l'override di faccia (UC-15) che prevale sul colore di figura, la
# regola di risoluzione di A08 (eff = colore della faccia se presente, altrimenti
# colore della figura se presente, altrimenti assente) anche su più facce
# indipendenti, la persistenza di has_color/color nel record via geo_figures_get
# e i rifiuti di A07/A08 (servizio NULL, figura inesistente, faccia inesistente).
# Con lo stub di C19 (mutazioni no-op che restituiscono GEO_OK) fallisce per
# asserzione sui test di successo e di rifiuto: C20 implementa la logica.
geo_add_unit_test(unit_colors SOURCES test_colors.c)

# Suite D02: contratto repository (coppia GREEN di D03). Verifica il
# comportamento comune della porta geo_store.h (utenti, punti, figure, versioni,
# transazioni) usando SOLO le firme della porta e geo_store_create(NULL), così
# D14 la ricompilerà identica contro SQLite (A14). Si compila contro il fake in
# memoria geo_store_fake (D03), che sostituisce lo stub minimo di D02. Il link a
# geo::store fornisce l'include path di geo_store.h (porta header-only, target
# INTERFACE); geo::store_fake fornisce i simboli del backend.
geo_add_unit_test(contract_store SOURCES test_store_contract.c LABEL contract)
target_link_libraries(contract_store PRIVATE geo::store geo::store_fake)

# Suite D14: contratto repository contro SQLite. È la STESSA fonte di
# contract_store (D02) ricompilata contro il mapping geo::store_sqlite (D05+)
# invece che contro il fake in memoria: verifica che fake e SQLite siano
# intercambiabili dietro la porta geo_store.h (A14, "la stessa suite compilata
# contro il mapping SQLite"). La suite usa geo_store_create(NULL), che per
# SQLite apre un database in memoria: l'isolamento di setUp/tearDown regge come
# per il fake. Il link a geo::store fornisce l'include path di geo_store.h;
# geo::store_sqlite fornisce i simboli del backend (target creato solo se
# l'amalgamation è vendored, A13).
geo_add_unit_test(contract_store_sqlite SOURCES test_store_contract.c LABEL contract)
target_link_libraries(contract_store_sqlite PRIVATE geo::store geo::store_sqlite)

# Suite D04: mapping punto su file (coppia RED di D05). Verifica il round-trip
# del punto (insert/get/update/delete con versione, owner, coordinate) su un
# handle da geo_store_create(path) reale (file temporaneo), la persistenza
# attraverso la riapertura dello store sullo stesso percorso, e i casi di
# errore (NOT_FOUND, CONFLICT, INVALID_ARG) come nel contratto. I test di
# persistenza discriminano il backend su file dal fake in memoria (D03, che
# ignora il path), quindi la suite non è coperta da contract_store.
#
# Stato GREEN (D05): l'amalgamation SQLite 3.53.4 è vendored in
# third_party/sqlite (A13) e la suite si compila contro il mapping vero
# src/store/geo_store_sqlite.c (target backend geo::store_sqlite, che linka la
# libreria vendored `sqlite`). Lo stub del mapping (stub_store_sqlite.c) è uscito
# dal build e resta su disco come scaffolding di test (pattern D02/D03).
geo_add_unit_test(store_point_sqlite SOURCES test_store_point_sqlite.c LABEL contract)
target_link_libraries(store_point_sqlite PRIVATE geo::store geo::store_sqlite)

# Suite D06: mapping figura su file (coppia RED di D07). Verifica il round-trip
# della figura (insert/get/update/delete con versione, label, owner, facce i cui
# vertex_ids referenziano punti, colori di figura e di faccia) su un handle da
# geo_store_create(path) reale (file temporaneo), la persistenza attraverso la
# riapertura dello store sullo stesso percorso e i casi di errore del contratto
# (CONFLICT, NOT_FOUND, INVALID_ARG). Controparte figura di store_point_sqlite
# (D04): i test di persistenza discriminano il backend su file dal fake in
# memoria (D03), quindi la suite non è coperta da contract_store.
#
# Stato RED (D06): il mapping figura in geo_store_sqlite.c è ancora lo stub di
# D05 (GEO_ERR_NOT_FOUND), quindi i test che esigono comportamento reale
# falliscono per asserzione. D07 implementa lo schema figure+facce+colori e il
# mapping per portare la suite a verde.
geo_add_unit_test(store_figure_sqlite SOURCES test_store_figure_sqlite.c LABEL contract)
target_link_libraries(store_figure_sqlite PRIVATE geo::store geo::store_sqlite)

# Suite D08: mapping facce e colori su file (coppia di D09). Verifica il
# round-trip delle facce orientate (orientamento = ordine dei vertex_ids, A03)
# e dei colori di figura e di faccia (presenza has_color distinta dal valore,
# A08, incluso il nero {0,0,0} presente vs assente) ai limiti che D06 copre
# solo parzialmente: facce fino al cap GEO_FACES_PER_FIGURE_MAX con ordine
# conservato, override di faccia persistito indipendentemente dal colore di
# figura, update che preserva l'override e persistenza attraverso la riapertura
# per facce e colori. La suite si compila contro il mapping SQLite vero
# geo::store_sqlite (D07 ha già incluso facce e colori nel mapping figura) e
# usa un handle su file temporaneo: i test di persistenza discriminano il
# backend su file dal fake in memoria (D03), quindi non è coperta da
# contract_store.
geo_add_unit_test(store_faces_colors_sqlite SOURCES test_store_faces_colors_sqlite.c LABEL contract)
target_link_libraries(store_faces_colors_sqlite PRIVATE geo::store geo::store_sqlite)

# Suite D10: transazioni e atomicità del record su SQLite (coppia RED di D11).
# Verifica il contratto delle transazioni della porta (begin/commit/rollback,
# rifiuto di nidificazione e di commit/rollback senza begin, A07 INVALID_ARG) e
# l'atomicità della scrittura: una figura con facce non resta mai persistita a
# metà, né nella vista di una transazione annullata (rollback atomico) né su
# disco attraverso la riapertura dello store. Il mapping SQLite ha già le
# transazioni native (D05/D07), quindi la suite può nascere GREEN: il residuo per
# D11 (fallimento del commit, fault injection) è dichiarato nel ticket D10. La
# suite usa SOLO le firme di geo_store.h e geo_store_create(NULL), quindi è
# riportabile al fake (D03) se D14 lo richiede.
geo_add_unit_test(store_transactions_sqlite SOURCES test_store_transactions_sqlite.c LABEL contract)
target_link_libraries(store_transactions_sqlite PRIVATE geo::store geo::store_sqlite)

# Suite D12: conflitto di modifica (coppia RED di D13). Verifica l'optimistic
# concurrency della porta (geo_store.h) sul mapping SQLite reale: update/delete
# con versione obsoleta -> GEO_ERR_CONFLICT (UC-18, A07, A15 P3.1) e la NON
# mutazione dello stato su conflitto (invariante X3 di A15), la concorrenza
# reale a due handle sullo stesso file (P3.2/O4.2: uno vince, l'altro CONFLICT
# e rilancia), la monotonia della versione (1 -> 2 -> 3), NOT_FOUND distinto da
# CONFLICT e i NULL documentati su update/delete. Usa un handle su file
# temporaneo e un secondo handle sullo stesso percorso per i test di
# concorrenza: il fake in memoria (D03) non condivide lo stato fra due
# geo_store_create(NULL), quindi la suite non è riportabile al fake ed è
# specifica del mapping su file, come le altre suite store_*_sqlite.
#
# Stato atteso: D05 (punti) e D07 (figure) hanno già implementato il controllo
# di versione nel mapping SQLite, quindi la suite può nascere GREEN; D13
# verifica la non-vacuità e dichiara il residuo (se esiste) nel suo ticket.
geo_add_unit_test(store_conflict_sqlite SOURCES test_store_conflict_sqlite.c LABEL contract)
target_link_libraries(store_conflict_sqlite PRIVATE geo::store geo::store_sqlite)

# Suite F01: regole username (coppia RED di F02). Verifica la validazione di
# puro schema dello username al confine del layer auth (A10, A15 M1.4): accetta
# username 3..32 caratteri del charset [a-z0-9_.-] (limiti e charset completo),
# rifiuta troppo corta/lunga, vuota, NULL o con un carattere fuori charset
# (maiuscole, spazi, accentati, simboli) -> GEO_ERR_INVALID_ARG (INVALID_ARGUMENT
# al filo, A07). Niente repository: la funzione geo_auth_validate_username è di
# puro schema (F01 unit; il duplicato e l'ordine schema-prima-del-repository a
# livello adapter sono di contract E08/E09). Con lo stub di F01 (geo_auth.c,
# geo_auth_validate_username che restituisce sempre GEO_ERR_INVALID_ARG)
# falliscono per asserzione i test di accettazione: F02 implementa la funzione
# in place nel target geo (pattern geo_auth.c di F04).
geo_add_unit_test(unit_auth_username SOURCES test_auth_username.c LABEL unit)

# Suite F03: hash e verifica password (coppia RED di F04). Verifica il formato
# PHC pbkdf2-sha256$<iter>$<salt>$<hash> (A10), il round-trip hash+verifica, il
# salt casuale per utente, le iterazioni configurabili (count basso nei test,
# budget A14), password 8..128 byte (limiti e byte binari), che il repository
# non riceva mai la password in chiaro (D03), e una verifica INDIPENDENTE del
# derivato contro libcrypto (PKCS5_PBKDF2_HMAC, EVP_sha256): prova che l'hash
# non sia solo autoconsistente ma sia PBKDF2-HMAC-SHA256 vero (M3.1).
#
# Link: geo::geo fornisce geo_auth.h e lo stub geo_auth.c in src/geo (pattern
# ramo C: il file di implementazione è stub in RED, F04 lo implementa in place);
# geo::store/geo::store_fake (D03) per il test di persistenza senza password in
# chiaro; OpenSSL::Crypto (keg brew openssl@3, autorizzato in A13) per la
# verifica indipendente nel test. find_package(OpenSSL) è idempotente (cached);
# F04 aggiungerà il suo per il link del target geo.
find_package(OpenSSL REQUIRED)
geo_add_unit_test(unit_auth_hash SOURCES test_auth_hash.c LABEL unit)
target_link_libraries(unit_auth_hash PRIVATE geo::store geo::store_fake OpenSSL::Crypto)

# Suite F05: registrazione (coppia RED di F06). Verifica il flusso di account
# creation al livello servizio (A10, UC-01): credenziali valide -> utente creato
# con id opaco e hash PHC persistito (mai la password in chiaro, D03), risposta
# solo-id (nessun token), username duplicato -> GEO_ERR_CONFLICT (ALREADY_EXISTS
# al filo), username/password non validi o input NULL -> GEO_ERR_INVALID_ARG, e
# il flusso completo ritrovabile via find_by_username/find_by_id con verifica
# PBKDF2 dell'hash. Il layer testato è geo_auth_register (src/geo/geo_auth_register.c,
# target geo): in RED (F05) lo stub rifiuta sempre, falliscono per asserzione i
# test di accettazione, duplicato, id unico e flusso completo; F06 lo implementa
# in place. Link: geo::geo fornisce geo_auth + geo_auth_register; geo::store/
# geo::store_fake (D03) per il repository utenti (backend fake).
geo_add_unit_test(unit_auth_register SOURCES test_auth_register.c LABEL unit)
target_link_libraries(unit_auth_register PRIVATE geo::store geo::store_fake)

# Suite F07: login e token (coppia RED di F08). Verifica il flusso completo
# registrazione (hash via geo_auth_hash_password, F04) -> login -> token: il
# login con credenziali corrette emette un token opaco valido (hex 64, risolve
# l'id utente), password errata e username inesistente indistinguibili
# (anti-enumerazione A10/M2.3), token non valido/scaduto rifiutato a ogni uso
# (M3.2/O3.1), token diversi per login diversi, token opaco senza l'id in chiaro.
# Il layer testato: geo_contract_login (adapter di E09, che F08 aggancia alla
# verifica PBKDF2 di F04) e geo_session (src/geo/geo_session.h/.c: stub in RED,
# F08 lo implementa in place nel target geo, pattern geo_auth.c di F04). Link:
# geo::geo fornisce geo_auth + geo_session; geo::geo_contract fornisce l'adapter
# login; geo::store/geo::store_fake (D03) per il repository utenti.
geo_add_unit_test(unit_auth_session SOURCES test_auth_session.c LABEL unit)
target_link_libraries(unit_auth_session PRIVATE geo::store geo::store_fake geo::geo_contract)

# Suite F09: guardia di autenticazione (coppia RED di F10). Verifica il
# contratto UC-16 (A09/A10/A15): ogni RPC protetta senza token, con token
# malformato, non valido o scaduto è rifiutata con esito uniforme
# (GEO_ERR_NOT_FOUND, UNAUTHENTICATED al filo) e la guardia agisce PRIMA
# dell'esecuzione (nessun effetto collaterale, invariante X3); Register/Login
# (scope ANON) restano raggiungibili senza token; il bearer è case-insensitive
# (RFC 7235). La guardia testata è geo_auth_check_context
# (src/geo/geo_auth_guard.h/.c): in RED lo stub rifiuta sempre, quindi
# falliscono per asserzione i test di accettazione (token valido) e di scope
# ANON; F10 implementa l'estrazione del bearer, la delega a geo_session_validate
# e il pass-through ANON. Link: geo::geo fornisce geo_session (F08) e lo stub
# geo_auth_guard; nessun altro target necessario.
geo_add_unit_test(unit_auth_guard SOURCES test_auth_guard.c LABEL unit)

# Suite F11: guardia di ownership (coppia RED di F12). Verifica il contratto
# UC-17 (A09/A15): la risorsa altrui è rifiutata con NOT_FOUND uniforme e
# l'handler NON viene invocato (nessun side effect, X3); l'anti-enumerazione
# (M2.1) con il confronto esplicito risorsa-altrui vs id-inesistente; l'ordine
# (M4.3) guardia prima della validazione di dominio; il positivo (A autorizzato
# sulle proprie risorse); l'invariante figura-punto (M4.2) e l'indipendenza
# delle risorse (O4.1). La guardia testata è geo_owner_guard_point/figure
# (src/geo/geo_owner_guard.h/.c): in RED lo stub rifiuta sempre, quindi
# falliscono per asserzione i test di accettazione (A sulle proprie risorse);
# F12 implementa la risoluzione e il confronto owner, collassando su NOT_FOUND
# anche l'id inesistente. Link: geo::geo fornisce geo_points/geo_figures e lo
# stub geo_owner_guard; nessun altro target necessario.
geo_add_unit_test(unit_owner_guard SOURCES test_owner_guard.c LABEL unit)

# Suite F13: flusso geometrico end-to-end attraverso il layer di servizio
# (coppia RED di F14). Verifica il flusso del ramo C al livello di servizio
# (geo_services.h, E10): crea punti -> crea figura -> aggiungi facce -> colori
# -> calcola area/volume, passando le guardie di confine (autenticazione F10
# PRIMA dell'handler, ownership F12 PRIMA degli handler per-id, ordine A09) e
# gli errori (volume su figura piana, topologia non valida, accesso a risorsa
# altrui, id inesistente). È la prima suite C++ del progetto: il layer di
# servizio è C++ (geo_services.h), quindi il target compila geo_services.cpp
# insieme al test: il wiring si testa come fonte, al livello unit della piramide
# A14, senza dipendere dal target transport (B07 lo compila, ma il suo link gRPC
# è gatediato su B11: il livello unit resta eseguibile senza grpc). Con lo stub
# di F13
# (compute_area/compute_volume in geo_services.cpp che restituiscono sempre
# GEO_ERR_INVALID_ARG) falliscono per asserzione i test che esigono il calcolo
# e i codici specifici (VOLUME_NOT_COMPUTABLE, TOPOLOGY): F14 implementa il
# wiring geometrico in place per portare la suite a verde.
geo_add_unit_test(unit_geo_flow
  SOURCES test_geo_flow.cpp
          ${CMAKE_SOURCE_DIR}/src/transport/geo_services.cpp
  LABEL unit)
target_link_libraries(unit_geo_flow PRIVATE geo::store geo::store_fake geo::geo_contract)
target_include_directories(unit_geo_flow PRIVATE ${CMAKE_SOURCE_DIR}/src/transport)
target_compile_options(unit_geo_flow PRIVATE -Wall -Wextra -Wpedantic)

# Suite E13: compatibilità protobuf del contratto (coppia RED di E14). Verifica
# package geometry.v1 e syntax proto3 (mai editions, A13), lo snapshot dei campi
# (nome/numero/tipo/cardinalità) e delle RPC (input/output unary) pinnato al
# contratto iniziale di E01, la forward compatibility (un campo aggiuntivo
# sconosciuto al client non rompe la deserializzazione) e i default di proto3.
#
# protoc 35.1 e la libreria protobuf sono installati (B11): la suite compila i
# .proto da proto/geometry/v1 con protoc e verifica la struttura sugli artefatti
# generati, senza dipendere dal codegen del target transport (E14). Il codegen
# per i test è isolato nella libreria contract_proto_gen, fuori dal target
# transport: E13 resta eseguibile indipendentemente da E14.
#
# Flag: il codice generato (.pb.cc) e gli header protobuf NON sono first-party,
# quindi niente strict set di B01 su di loro; gli header generati e quelli di
# protobuf sono include di sistema per il test (i warning dal codegen o dalla
# libreria non devono inquinare la build del test first-party, compilato con la
# baseline warning C++ -Wall -Wextra -Wpedantic come unit_geo_flow). La suite è
# C++ perché la verifica usa la reflection del protobuf C++ (A13).
find_package(Protobuf CONFIG REQUIRED)

set(_e13_proto_dir ${CMAKE_SOURCE_DIR}/proto)
set(_e13_proto_srcs
  ${_e13_proto_dir}/geometry/v1/common.proto
  ${_e13_proto_dir}/geometry/v1/auth.proto
  ${_e13_proto_dir}/geometry/v1/points.proto
  ${_e13_proto_dir}/geometry/v1/figures.proto
  ${_e13_proto_dir}/geometry/v1/geometry.proto)

# Libreria del codegen protobuf per i test (E13). Compila le .pb.cc generate da
# protoc in un target separato, con flag non-strict: il codice generato non è
# first-party e -Werror non è il gate giusto (B01 §2.3 applica lo strict solo al
# first-party). Pubblica protobuf::libprotobuf così il consumatore la linka.
add_library(contract_proto_gen STATIC)
target_link_libraries(contract_proto_gen PUBLIC protobuf::libprotobuf)
target_include_directories(contract_proto_gen PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
protobuf_generate(
  TARGET contract_proto_gen
  IMPORT_DIRS ${_e13_proto_dir}
  PROTOS ${_e13_proto_srcs})

geo_add_unit_test(contract_proto_compat SOURCES test_contract_proto_compat.cpp LABEL contract)
target_link_libraries(contract_proto_compat PRIVATE contract_proto_gen)
target_compile_options(contract_proto_compat PRIVATE -Wall -Wextra -Wpedantic)
get_target_property(_e13_proto_inc protobuf::libprotobuf INTERFACE_INCLUDE_DIRECTORIES)
if(_e13_proto_inc)
  target_include_directories(contract_proto_compat SYSTEM PRIVATE ${_e13_proto_inc})
endif()
target_include_directories(contract_proto_compat SYSTEM PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
