# grpc-geometry-server

Server gRPC in C per geometrie 3D. Il dominio geometrico vive in C puro, il trasporto gRPC usa la API C++ ufficiale dietro un sottile adapter, la persistenza resta astratta con SQLite come prima implementazione. Le decisioni di dipendenze e standard stanno nei ticket A13 e B01 del grafo Atlas, con la specifica completa in `STANDARD-C.md`.

## Grafo Atlas

Il grafo Atlas &egrave; stato costruito con Opus 5. Tutti i 98 blocchetti del grafo sono stati eseguiti da deepseek-v4-flash; il tempo complessivo impiegato &egrave; stato una notte.

L'esecuzione ha totalizzato 746.430.541 token, 7.372 richieste API e un costo di $4,67 USD.

![Utilizzo deepseek-v4-flash per la costruzione del grafo Atlas](.atlas/graphs/grpc-geometry-server/assets/deepseek-v4-flash-usage-2026-08-16.png)

La dashboard &egrave; disponibile in [`.atlas/graphs/grpc-geometry-server/dashboard.html`](.atlas/graphs/grpc-geometry-server/dashboard.html).

## Guida operativa

Build, avvio, arresto, test, superficie gRPC, errori e limiti noti stanno in [`OPERATIONS.md`](OPERATIONS.md) (nodo G07).

## Layout delle sorgenti

La separazione fra dominio, trasporto, persistenza e test è netta, come da B02.

```
proto/          # contratto gRPC proto3 (E01); il codegen avviene a build (E14)
  geometry/v1/  # package geometry.v1 (E01): common, auth, points, figures, geometry
src/
  geo/          # dominio in C puro: moduli geo_<modulo>.h/.c, standard C11 strict
  store/        # persistenza in C: porta repository, fake, mapping SQLite
  transport/    # adapter C++17 che collega il dominio C alla API gRPC C++
  server/       # main del processo server e wiring dei servizi
test/
  unit/         # unit test in C con Unity vendored
  integration/  # integration test C++ gRPC contro un server locale
third_party/    # vendored: sqlite (amalgamation 3.53.4) e unity (v2.7.0)
build/          # out-of-source, fuori dal repo
```

## Cosa entra e cosa resta fuori

Entrano nel repo (versionati):

- il codice first-party in `src/`, i test in `test/`, il contratto in `proto/`;
- il vendored di proposito in `third_party/` (`sqlite3.c`/`sqlite3.h`, `unity.c`/`unity.h`/`unity_internals.h`), pinnato da A13 perché la portabilità lo richiede dentro il repo;
- la configurazione di build (`CMakeLists.txt`, `CMakePresets.json`), la documentazione e il governo (`README.md`, `STANDARD-C.md`, `CLAUDE.md`, `.atlas/`, `.claude/`).

Restano fuori (regola in `.gitignore`):

- `build/` intera: cache CMake, oggetti, librerie, binari, preset artifacts;
- gli artefatti protobuf generati: vivono solo sotto la build tree, mai in `proto/`;
- file temporanei e IDE: `.DS_Store`, `*.o`, `*.a`, `*.dylib`, `*.dSYM/`, `__pycache__/`, `.vscode/`, `.idea/`, `*.xcodeproj`.

Nota: la persistenza vive in `src/store/`, separata dal dominio. La porta repository di D01 non dipende da SQLite; il fake e i mapping SQLite sono implementazioni della stessa porta.
