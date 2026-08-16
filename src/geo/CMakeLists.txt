# Target dominio geometrico in C puro (B02: src/geo), definito e verificato in
# B06. È il cuore del dominio: nessuna dipendenza da gRPC o SQLite (il dominio
# resta puro, A13/B02), flag strict C11 di B01 (STANDARD-C.md §2) applicati via
# geo_strict_c_flags. I moduli reali sono arrivati con il ramo C: geo_point
# (C02), geo_points (C04), geo_figures (C10/C12). geo_common.h è header-only
# (solo tipi condivisi, niente .c associato) e si raggiunge via l'include dir
# PUBLIC.
#
# Esposizione ai consumatori a valle:
#  - alias namespaced geo::geo: i consumer (adapter transport di B07, unit test
#    di B08, porta store del ramo D) linkano geo::geo, non il nome locale del
#    target;
#  - include dir PUBLIC: gli header geo_*.h restano raggiungibili con
#    #include "geo_point.h" da chiunque linki il target.
#
# Proprietà deliberate:
#  - POSITION_INDEPENDENT_CODE NON è impostato: tutti i target first-party sono
#    librerie statiche e l'artefatto finale è l'eseguibile server (B03), quindi
#    il link statico non richiede codice position-independent. Se un domani
#    l'adapter o il server diventassero una shared library, il PIC va aggiunto
#    qui (decisione B06, 2026-08-16).
#
#    geo_auth (F03/F04, F01/F02): hash e verifica password (F03/F04) e
#    validazione username (F01/F02) del layer auth (A10), modulo di dominio in C
#    puro come geo_points/geo_figures. In RED (F03) il file è uno stub che fa
#    fallire la suite unit_auth_hash; F04 lo implementa con PBKDF2-HMAC-SHA256
#    via libcrypto (openssl@3, autorizzato in A13) e aggiunge qui il link
#    OpenSSL::Crypto. geo_auth_validate_username (F01/F02) è di puro schema,
#    senza dipendenze: in RED (F01) è uno stub che fa fallire la suite
#    unit_auth_username, F02 lo implementa in place. find_package(OpenSSL) è
#    idempotente (cached: lo dichiara anche test/unit per la verifica
#    indipendente F03).
#    Il link è PUBLIC perché geo_auth.c usa i simboli libcrypto: i consumer del
#    dominio (transport, server, test) li ricevono al link. La scelta PUBLIC
#    segue la direttiva F04 e il piano dichiarato in F03.
#
#    geo_session (F07/F08): store sessioni/token del layer auth (A10). In RED
#    (F07) il file è uno stub che fa fallire la suite unit_auth_session; F08 lo
#    implementa in place (pattern geo_auth.c): token opachi 32 byte hex via
#    arc4random_buf, mappa token -> {user_id, expires_at}, TTL 24h. Nessuna
#    dipendenza oltre geo_common.h: modulo di dominio C puro come geo_auth.
#
#    geo_auth_register (F05/F06): flusso di registrazione al livello servizio
#    (A10, UC-01), la parte che E09 lascia a F05/F06 (geo_contract_register
#    valida solo schema e univocità, non persiste). In RED (F05) lo stub fa
#    fallire la suite unit_auth_register; F06 lo implementa in place (pattern
#    geo_auth.c/geo_session.c): validazione schema, univocità, assegnazione id,
#    geo_auth_hash_password (F04), insert e ritorno dell'id. Vive in un file
#    separato da geo_auth.c perché riferisce i simboli della porta repository
#    (geo_store_*), che il target geo risolve al link solo dove il backend è
#    presente: l'isolamento in un proprio translation unit evita di trascinare
#    le dipendenze store nei consumer che non chiamano geo_auth_register.
#    geo_auth.h include geo_store.h (la firma porta geo_store *): da qui
#    l'include dir PUBLIC di src/store sotto.
#
#    geo_auth_guard (F09/F10): guardia di autenticazione al confine gRPC (A09,
#    A10, UC-16). Estrae il bearer token dall'header Authorization, lo valida
#    contro lo store sessioni e risolve l'id canonico (geo_owner_id). In RED
#    (F09) il file è uno stub che rifiuta sempre (la suite unit_auth_guard
#    fallisce per asserzione); F10 lo implementa in place (pattern geo_auth.c/
#    geo_session.c). Consumato dall'interceptor C++ (B07/E14), che lo chiama per
#    ogni RPC protetta con lo scope derivato dal nome del metodo gRPC.
#
#    geo_owner_guard (F11/F12): guardia di ownership al confine gRPC (A09,
#    A10, UC-17, M2.1/M4.1 di A15). Risolve la risorsa target (punto o figura)
#    per id e confronta record.owner con l'id dal contesto; su mismatch o id
#    inesistente risponde GEO_ERR_NOT_FOUND uniforme (anti-enumerazione), prima
#    di invocare l'handler. In RED (F11) il file è uno stub che rifiuta sempre
#    (la suite unit_owner_guard fallisce per asserzione sui test di
#    accettazione); F12 lo implementa in place (pattern geo_auth_guard.c di
#    F10). Consumato dall'adapter C++ (B07/E14) prima di ogni handler per-id.

find_package(OpenSSL REQUIRED)

add_library(geo STATIC
  geo_point.c
  geo_points.c
  geo_figures.c
  geo_auth.c
  geo_auth_register.c
  geo_session.c
  geo_auth_guard.c
  geo_owner_guard.c)

target_link_libraries(geo PUBLIC OpenSSL::Crypto)

# Alias namespaced: contratto di esposizione del target verso i consumatori.
add_library(geo::geo ALIAS geo)

# Include dir PUBLIC di src/geo (header del dominio) e di src/store (porta
# repository): geo_auth.h (F05/F06) dichiara geo_auth_register con geo_store * e
# include geo_store.h, quindi i consumer di geo::geo vedono anche la porta. La
# porta è header-only (INTERFACE di D01); i simboli del backend si risolvono al
# link dove il backend è presente (test con geo::store_fake, server con
# geo::store_sqlite).
target_include_directories(geo PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/../store)

geo_strict_c_flags(geo)
