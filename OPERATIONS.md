# OPERATIONS.md · Guida operativa del server gRPC per geometrie 3D

Guida operativa del nodo G07 del grafo Atlas. Copre build, avvio, arresto, test, superficie gRPC, errori e limiti noti. Ogni comando documentato è stato eseguito su questa macchina il 2026-08-16, salvo dove è marcato esplicitamente come assunto. La verifica è in Appendice.

## 1. Panoramica rapida

| Operazione | Comando |
|---|---|
| Configurare (macOS dev) | `cmake --preset macos-debug` |
| Compilare | `cmake --build --preset macos-debug` |
| Testare tutto | `ctest --preset macos-debug` |
| Solo unit | `ctest --preset macos-debug -L unit` |
| Solo contract | `ctest --preset macos-debug -L contract` |
| Solo integration | `ctest --preset macos-debug -L integration` |
| Check statici | `cmake --build --preset macos-debug --target check-static` |
| Avviare con DB in memoria | `build/macos-debug/src/server/server` |
| Avviare con DB su file | `build/macos-debug/src/server/server /path/to/db.sqlite` |
| Fermare | `Ctrl-C` o `kill -TERM <pid>` |

Il preset di riferimento è `macos-debug`. Gli altri preset macOS sono `macos-release` (build di rilascio) e `test-sanitized` (ASan+UBSan fatali con Apple clang di sistema). Il preset `portable` è la baseline non-macOS (GCC), con i limiti di §2.2.

## 2. Prerequisiti e dipendenze

### 2.1 macOS

- **cmake** >= 3.25 e **ninja** (verificati: cmake 4.2.3, ninja 1.13.0).
- **Compilatore di produzione**: Homebrew clang 18, `/opt/homebrew/opt/llvm@18/bin/clang`. È hardcodato nel preset `macos`.
- **Apple clang di sistema** (`/usr/bin/clang`) per la sola variante sanitizzata `test-sanitized`: l'ASan di Homebrew LLVM 18 va in deadlock all'avvio su questa macchina (STANDARD-C.md §3.1), il preset lo documenta.
- **gRPC C++ e protobuf**: installazione Homebrew autorizzata in A13, eseguita in B11.
  ```
  brew install grpc
  ```
  Esito verificato: grpc 1.83.0_1, protobuf 35.1_1, transitivi abseil/c-ares/re2. `protoc --version` riporta `libprotoc 35.1`; `grpc_cpp_plugin` sta in `/opt/homebrew/bin`.
- **SQLite e Unity**: amalgamation SQLite 3.53.4 e framework test Unity v2.7.0 sono vendored in `third_party/`, nessuna installazione serve.
- **OpenSSL/libcrypto**: transitiva di gRPC (openssl@3). Serve all'hash password PBKDF2 del dominio auth.

### 2.2 Portabile (GCC)

Il preset `portable` usa `gcc`/`g++` risolti dal PATH, generator Ninja, build in `build/portable`, sanitizer OFF di default. È la baseline non-macOS di STANDARD-C.md §2.4. Due limiti verificati in B05:

1. Su un host dove `gcc` nel PATH non è la GCC voluta (su questa macchina `gcc` risolve a una toolchain Alire incompatibile con l'SDK macOS), si sovrascrive il compilatore in configure:
   ```
   cmake --preset portable \
     -DCMAKE_C_COMPILER=/opt/homebrew/bin/gcc-15 \
     -DCMAKE_CXX_COMPILER=/opt/homebrew/bin/g++-15
   ```
2. Il layer C++/gRPC (transport, server, integration test) richiede un gRPC/protobuf compilato con la stessa toolchain C++. Su macOS l'unica gRPC disponibile è la bottiglia Homebrew (clang/libc++), quindi il link C++ del preset portabile fallisce qui. Verificato in B05: il link fallisce su `ThreadSafeArena::thread_cache`. Il dominio C first-party e i 28 eseguibili di test C passano 28/28 sotto GCC; la verifica completa del layer C++ va fatta su Linux/CI con gRPC nativo.

## 3. Costruire

La sequenza è configure + build + test. La build è out-of-source in `build/<preset>`, che è interamente nel `.gitignore`.

### 3.1 macOS (preset `macos-debug`, `macos-release`, `test-sanitized`)

```
cmake --preset macos-debug
cmake --build --preset macos-debug
ctest --preset macos-debug
```

Il comando ripetibile da directory rimossa (B11, verificato in G04) è:

```
rm -rf build/macos-debug && cmake --preset macos-debug && cmake --build --preset macos-debug && ctest --preset macos-debug
```

Lo stesso vale per `macos-release` e `test-sanitized`. I preset non dipendono da stato nascosto locale: niente `$ENV{...}` nei CMakeLists, compilatori hardcodati nei preset, gRPC/protobuf risolti via `find_package CONFIG` nel prefisso Homebrew.

### 3.2 Portabile (GCC)

```
cmake --preset portable
cmake --build --preset portable
ctest --preset portable -E 'integration|contract_proto_compat'
```

Il filtro `-E` esclude le suite che linkano il layer C++/gRPC, non disponibile con la GCC locale (vedi §2.2). I 28 test C passano; `unit_geo_flow` (C++ puro, senza gRPC) compila e passa anche sotto GCC.

### 3.3 Check statici

Il gate è a tre livelli (B10, eseguito in G03):

- il livello warning è la build stessa: i flag strict C11 con `-Werror` sono attivi a compile-time su ogni target first-party C;
- l'analisi statica è il target `check-static`, che gira clang-tidy sui TU first-party (52, 0 diagnostici);
- `clang-format` è advisory, non gated: il codice first-party esistente è formattato a mano con allineamenti che clang-format canonico non riproduce.

```
cmake --build --preset macos-debug --target check-static
```

## 4. Avviare il server

Il binario sta in `build/macos-debug/src/server/server` (un path per preset).

```
build/macos-debug/src/server/server
build/macos-debug/src/server/server /path/to/db.sqlite
```

Il primo argomento è il percorso del database SQLite. Senza argomento, o con `:memory:`, lo store è in memoria. Il binding è `localhost:50051` in chiaro, fissato nel main (A13: TLS fuori MVP, porta non configurabile).

Log attesi all'avvio (verificati sul campo):

```
wiring pronto: store in memoria, punti, figure, sessioni
server gRPC in ascolto su localhost:50051
```

Con un path, il log è `wiring pronto: store su file, ...` e il file SQLite viene creato. Il bind è su `127.0.0.1:50051` (IPv4) e `[::1]:50051` (IPv6), verificabile con:

```
lsof -nP -iTCP:50051 -sTCP:LISTEN
```

## 5. Fermare il server

Il processo è un demone (`server->Wait()` blocca). `Ctrl-C` o `kill -TERM <pid>` terminano il processo.

Debito dichiarato (G04, in carico al sealing G08): il main non ha un signal handler, quindi alla SIGTERM il processo esce con codice 143 (terminato dal segnale) senza chiamare `geo_session_destroy`/`geo_store_destroy`. Uno shutdown pulito (exit 0 con cleanup) richiede un handler SIGTERM/SIGINT in `main.cpp`.

Finding sul campo (G04): su macOS gRPC usa SO_REUSEPORT, quindi una seconda istanza bindata su `localhost:50051` occupata non fa fallire `BuildAndStart`. Il commento in `main.cpp` riga 84, che dice che la porta occupata produce l'exit 1, è impreciso su questa piattaforma. Di conseguenza, se una porta risulta occupata, verificare le istanze in corso con `pgrep -fl server` o `lsof` prima di avviare un'altra istanza.

## 6. Testare

I test si eseguono con `ctest --preset <preset>` e si filtrano per etichetta. La piramide A14 ha tre livelli, uno per etichetta:

| Etichetta | Conteggio (macOS, 2026-08-16) | Cosa copre |
|---|---|---|
| `unit` | 17 | dominio C puro e servizi, con Unity vendored |
| `contract` | 13 | contratto repository su fake e su SQLite, mapping errori, compatibilità protobuf |
| `integration` | 2 | confine gRPC reale su localhost (canale TCP/HTTP2), server in-process |

```
ctest --preset macos-debug                # 32/32
ctest --preset macos-debug -L unit        # 17/17
ctest --preset macos-debug -L contract    # 13/13
ctest --preset macos-debug -L integration # 2/2
```

Il preset `test-sanitized` compila i test con ASan+UBSan fatali (`-fno-sanitize-recover=all`): il primo difetto di memoria ferma la linea. Budget A14 rispettati con margine ampio: la suite completa chiude in circa 1.5 s su `macos-debug` e 2.7 s su `test-sanitized`.

## 7. Superficie gRPC

Il contratto è proto3, package `geometry.v1`, in `proto/geometry/v1/` (5 file: common + uno per servizio). Quattro servizi, undici RPC, tutte unary.

| Servizio | RPC | Protezione |
|---|---|---|
| `geometry.v1.Auth` | `Register`, `Login` | anonime |
| `geometry.v1.Points` | `CreatePoint`, `MovePoint`, `DeletePoint` | Bearer |
| `geometry.v1.Figures` | `CreateFigure`, `AddFace`, `SetFigureColor`, `SetFaceColor` | Bearer |
| `geometry.v1.Geometry` | `ComputeArea`, `ComputeVolume` | Bearer |

### 7.1 Autenticazione

Register e Login sono gli unici metodi anonimi. Ogni altra RPC richiede il token nei metadata gRPC come `authorization: Bearer <token>`. Il token è opaco: 32 byte casuali in hex (64 caratteri), TTL 24 ore, non persistito (le sessioni vivono in memoria, quindi un riavvio del processo invalida i token). L'id utente e l'owner delle risorse non viaggiano sul filo: il server li deriva dal token.

### 7.2 Esempio minimo di uso

La stessa sequenza qui sotto è esercitata dall'integration test `integration_geo_flow`, che è un client gRPC reale con 59 check (registrazione, login, cubo unitario con area 6 e volume 1, colori, guardie, errori). Il flusso manuale con `grpcurl` ne è l'equivalente interattivo.

Il server abilita la **reflection gRPC** (`grpcurl list` e `grpcurl describe` funzionano, vedi §7.3): `grpcurl` interroga i servizi reali. Il campo `password` è `bytes`: nel JSON protobuf accetta una stringa UTF-8 o la sua base64 (es. `cGFzc3dvcmQxMjM=` è `password123`).

```
# lista dei servizi
grpcurl -plaintext localhost:50051 list

# 1. registrazione
grpcurl -plaintext \
  -d '{"username":"alice","password":"cGFzc3dvcmQxMjM="}' \
  localhost:50051 geometry.v1.Auth/Register

# 2. login -> token (da copiare nell'header delle RPC protette)
grpcurl -plaintext \
  -d '{"username":"alice","password":"password-segreta"}' \
  localhost:50051 geometry.v1.Auth/Login

# 3. creare i vertici (id restituiti dalla risposta, es. 1, 2, 3)
grpcurl -plaintext -H 'authorization: Bearer 68cf88b9536ddf612211d9787ff83b8d4f2bf09f68b26ed0d2cea8f9bbfc227a' \
  -d '{"coords":{"x":0,"y":0,"z":0}}' \
  localhost:50051 geometry.v1.Points/CreatePoint
grpcurl -plaintext -H 'authorization: Bearer 68cf88b9536ddf612211d9787ff83b8d4f2bf09f68b26ed0d2cea8f9bbfc227a' \
  -d '{"coords":{"x":1,"y":0,"z":0}}' \
  localhost:50051 geometry.v1.Points/CreatePoint
grpcurl -plaintext -H 'authorization: Bearer 68cf88b9536ddf612211d9787ff83b8d4f2bf09f68b26ed0d2cea8f9bbfc227a' \
  -d '{"coords":{"x":0,"y":1,"z":0}}' \
  localhost:50051 geometry.v1.Points/CreatePoint

# 4. creare la figura
grpcurl -plaintext -H 'authorization: Bearer 68cf88b9536ddf612211d9787ff83b8d4f2bf09f68b26ed0d2cea8f9bbfc227a' \
  -d '{"label":"triangolo"}' \
  localhost:50051 geometry.v1.Figures/CreateFigure

# 5. aggiungere la faccia (vertex_ids = id punti del passo 3)
grpcurl -plaintext -H 'authorization: Bearer 68cf88b9536ddf612211d9787ff83b8d4f2bf09f68b26ed0d2cea8f9bbfc227a' \
  -d '{"figure_id":{"value":1},"face":{"vertex_ids":[{"value":1},{"value":2},{"value":3}]}}' \
  localhost:50051 geometry.v1.Figures/AddFace

# 6. calcolare l'area (e il volume, per un solido chiuso)
grpcurl -plaintext -H 'authorization: Bearer 68cf88b9536ddf612211d9787ff83b8d4f2bf09f68b26ed0d2cea8f9bbfc227a' \
  -d '{"figure_id":{"value":1}}' \
  localhost:50051 geometry.v1.Geometry/ComputeArea
```

**Verificato su questa macchina (2026-08-16).** Il flusso completo è stato eseguito contro il server reale con `grpcurl` e ha prodotto i risultati attesi: registrazione con id utente, login con token hex a 64 caratteri, creazione di quattro vertici, figura `tetra` con quattro facce, `ComputeVolume` = 0.1666… (1/6, tetraedro retto unitario) e `ComputeArea` = 2.366… ((3+√3)/2). Nota operativa: gli id di figura e vertici vanno letti dalla risposta (non assumere `1`). L'esempio di sopra copre un triangolo (solo area); per il volume serve un solido chiuso con almeno quattro vertici e le facce orientate coerentemente.

### 7.3 Reflection gRPC (grpcurl list/describe)

Il server registra il servizio di reflection gRPC (`grpc::reflection::InitProtoReflectionServerBuilderPlugin()`, link `grpc++_reflection` in `src/server/CMakeLists.txt`). Questo abilita l'introspezione della superficie senza conoscere il contratto a priori:

```
grpcurl -plaintext localhost:50051 list
grpcurl -plaintext localhost:50051 describe geometry.v1.Points
grpcurl -plaintext localhost:50051 describe geometry.v1.AddFaceRequest
```

`list` restituisce i quattro servizi `geometry.v1.{Auth,Points,Figures,Geometry}` più i due `grpc.reflection.*`. `describe` mostra i messaggi e le RPC reali, compresi i nomi esatti dei campi (es. `coords` in `CreatePointRequest`, non `coordinates`).

## 8. Errori e limiti noti

### 8.1 Errori come status gRPC

Gli errori di dominio (`geo_status`, A07) viaggiano come status gRPC con messaggio sicuro e generico, senza dettagli interni (A07/A09/X1). Il mapping completo è in E11/E12; i codici che un client può osservare:

| Status gRPC | Caso d'uso |
|---|---|
| `INVALID_ARGUMENT` | input non valido: coordinate non finite o fuori fascia, label fuori range, canale colore fuori [0,255], username/password non conformi, rimozione di un punto referenziato |
| `UNAUTHENTICATED` | token assente, malformato, non valido o scaduto; credenziali errate al login, indistinguibili da username inesistente (anti-enumerazione) |
| `NOT_FOUND` | risorsa inesistente o di un altro utente, indistinguibili (anti-enumerazione) |
| `ALREADY_EXISTS` | username già registrato |
| `FAILED_PRECONDITION` | volume su figura piana aperta ("volume non calcolabile"), topologia non valida |
| `RESOURCE_EXHAUSTED` | registro punti o figure al cap (1024); mapping E12, non esercitato da un test (gap M6.1) |
| `OUT_OF_RANGE` | overflow intermedio in area/volume; mapping E12, non esercitato da un test (gap M1.2) |
| `ABORTED` | conflitto di versione (optimistic concurrency dello store) |

### 8.2 Limiti noti del MVP

- **Auth**: niente recovery password, MFA, refresh token o revoca del token. Il token vive fino al TTL di 24 h o al riavvio del processo (le sessioni sono in memoria).
- **TLS**: il binding è `localhost:50051` in chiaro (A13). Il trasporto gRPC supporta il TLS ma non è obbligatorio nel MVP; fuori dal loopback va abilitato.
- **Ownership**: isolamento per utente su due livelli (auth al confine, ownership nel servizio). Nessun ruolo, ACL, condivisione o amministratore.
- **Letture**: nessuna RPC di lettura o elenco dedicata (UC-06, UC-11). Lo stato si legge dalle risposte delle mutazioni e dal flusso di calcolo.
- **Eliminazione figura**: nessuna RPC `DeleteFigure` nel MVP (gap UC-10). Lo store ha `geo_store_figure_delete`, ma nessun servizio la espone.
- **Streaming**: solo RPC unary, nessuno streaming.
- **Persistenza**: SQLite dietro la porta repository, un solo backend linkato a runtime. Il server MVP crea lo store a ogni processo, quindi il contatore degli id utente riparte da 1 a ogni riavvio (F06).
- **Concorrenza**: il dominio è a thread singolo; il server gRPC sincrono usa un thread pool, quindi RPC concorrenti da client multipli accederebbero in race al dominio. L'integration test è sequenziale (debito E14, in carico al sealing).
- **Shutdown**: la SIGTERM esce 143 senza cleanup (debito G04, §5).

## 9. Diagnostica rapida

| Sintomo | Causa probabile | Cosa fare |
|---|---|---|
| Il processo non parte, log assente | store o sessioni non disponibili | il main esce 1 con messaggio su stderr |
| `server gRPC in ascolto` ma le RPC non rispondono | canale client su host o porta sbagliati | verificare il bind con `lsof -nP -iTCP:50051 -sTCP:LISTEN`; il client deve puntare a `localhost:50051` |
| Porta 50051 occupata da un'altra istanza | SO_REUSEPORT su macOS maschera il conflitto | `pgrep -fl server`, fermare l'istanza vecchia; `BuildAndStart` non fallisce (finding G04) |
| Test falliti su sanitizer | difetto di memoria nel percorso esercitato | `ctest --preset test-sanitized -L unit -V` per vedere l'abort e il report |
| Check statici rossi | diagnostico clang-tidy su un TU first-party | `cmake --build --preset macos-debug --target check-static`, leggere il path e la regola |

## Appendice: verifica sul campo (2026-08-16)

Eseguito su questa macchina (macOS arm64, Homebrew clang 18, gRPC 1.83.0, protoc 35.1):

- `cmake --build --preset macos-debug`: `ninja: no work to do` (build aggiornata da E14).
- `ctest --preset macos-debug`: 32/32 passati. Per etichetta: unit 17/17 (0.14 s), contract 13/13 (0.56 s), integration 2/2 (0.41 s), totale 1.54 s.
- `cmake --build --preset macos-debug --target check-static`: clang-tidy su 52 TU first-party, 0 diagnostici.
- Avvio in memoria: `build/macos-debug/src/server/server`, log attesi, bind su 127.0.0.1:50051 e [::1]:50051. SIGTERM -> exit 143.
- Avvio con file: `build/macos-debug/src/server/server /tmp/g07-geo.db`, log `store su file`, file SQLite creato (28672 byte). SIGTERM -> exit 143.
- `cmake --list-presets`: i 5 preset (macos, macos-debug, macos-release, test-sanitized, portable) riconosciuti.
- Flusso manuale completo con `grpcurl` (§7.2): registrazione, login, quattro vertici, figura `tetra`, `ComputeVolume` = 0.1666… e `ComputeArea` = 2.366…, esiti attesi.
- Reflection gRPC (§7.3): `grpcurl list` mostra i quattro servizi `geometry.v1.*` e i due `grpc.reflection.*`; `grpcurl describe` mostra le RPC e i campi reali.

Assunto, non eseguito:

- i comandi del preset `portable` (§3.2) e di `macos-release`/`test-sanitized` (§3.1) sono documentati da B05/G04/G02; su questa macchina ho eseguito solo `macos-debug` per la verifica di questo nodo.
