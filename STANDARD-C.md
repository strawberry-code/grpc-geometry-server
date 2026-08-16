# STANDARD-C.md · Standard C, flag di build e convenzioni del dominio

Riferimento del nodo **B01** del grafo Atlas. Definisce lo standard C, i flag di compilazione, la policy sui warning, le impostazioni sanitizer per i test, le convenzioni del dominio C e ciò che è escluso. I nodi a valle lo consumano: **B03** (progetto CMake) ne traduce i flag in proprietà dei target, **B10** (check statici) costruisce la pipeline di verifica sui warning qui fissati.

## 1. Standard C

Lo standard del dominio è **C11 (ISO/IEC 9899:2011)**, pinnato con `-std=c11`.

Motivazione:

- A13 lo fissa già per il dominio geometrico in C puro; B01 lo conferma e lo rende operativo.
- C17 è solo un rilascio di defect-fix su C11, senza feature nuove utili a questo progetto. Non c'è niente da guadagnare a spostare il pin.
- C23 non ha ancora maturità uniforme di toolchain (Apple clang e gcc lo supportano in modo disomogeneo) e le sue feature non servono al MVP.
- `-std=c11` (forma strict, non `gnu11`) disattiva le estensioni GNU che clang 18 abilita di default (usa `gnu17`) e rende il codice più portabile.

Nota su `<threads.h>`: la libreria C di Apple non implementa i thread C11. Se il codice C del dominio avesse bisogno di threading si usa POSIX `pthreads`, non `<threads.h>`. In pratica la concorrenza vive al confine C++ dell'adapter (B07), quindi è probabile che il dominio resti a thread singolo.

## 2. Compilatore e flag

Toolchain di riferimento verificata su questa macchina il 2026-08-15: `clang 18.1.8` (Homebrew, `/opt/homebrew/opt/llvm@18/bin/clang`, target arm64-apple-darwin25.5.0). Tutti i flag sotto sono stati verificati compilando un file C11 conforme con `-Werror` (nessun falso positivo) e provando che i warning scattino davvero sui costrutti vietati.

### 2.1 Flag di baseline

```
-std=c11 -Wall -Wextra -Wpedantic
```

### 2.2 Flag strict aggiuntivi (tutti attivi, tutti con `-Werror`)

```
-Wconversion                  # conversioni implicite che perdono valore (double->int, double->float); rilevante in codice geometrico
-Wshadow                      # variabili ombra
-Wstrict-prototypes           # in C impone f(void), non f()
-Wold-style-definition
-Wmissing-prototypes          # ogni funzione esterna deve essere dichiarata in un header; impone la disciplina header/sorgente
-Wmissing-variable-declarations   # (clang) variabili globali senza dichiarazione precedente in header
-Wformat=2                    # controllo delle stringhe di formato
-Wnull-dereference
-Wundef                       # macro indefinita in #if
-Wwrite-strings               # i literal stringa sono const char[]
-Wvla                         # VLA vietati (sezione 5)
-Wcast-align                  # cast potenzialmente disallineati; conta su arm64
-Wshorten-64-to-32            # (clang) troncamento 64->32; conta su arm64 dove long è 64 bit
-Wsign-conversion             # conversioni implicite di segno
-Wunreachable-code            # (clang) codice irraggiungibile
```

### 2.3 `-Werror` e perimetro

`-Werror` è attivo **sempre** sul codice first-party (dominio C e suoi test unitari). I warning non si silenziano a livello globale: una soppressione locale è ammessa solo con un commento che spiega il perché (eccezione motivata, mai per fretta).

**Eccezione strutturale:** il codice di terze parti vendored si compila con flag rilassati oppure con gli include trattati come di sistema (`-isystem`), senza `-Werror`. Riguarda `sqlite3.c`/`sqlite3.h` (amalgamation) e `unity.c`/`unity.h` (framework di test). Il set strict vale solo per il codice first-party. La policy del C++ dell'adapter (B07) è separata e fuori dallo scope di B01.

### 2.4 Portabilità del set di flag

`-Wmissing-variable-declarations`, `-Wshorten-64-to-32` e `-Wunreachable-code` sono specifici di clang. La soluzione (nodo B05, 2026-08-16): il gating è implementato in `geo_strict_c_flags` (`CMakeLists.txt`), che applica i tre flag solo quando `CMAKE_C_COMPILER_ID` matchea `Clang`; sotto GCC non scattano. La mappa degli equivalenti GCC (da B04): `-Wshorten-64-to-32` è coperto da `-Wconversion`, già nel set strict di baseline (su GCC il troncamento 64->32 è già avvertito, nessun flag aggiuntivo); `-Wmissing-variable-declarations` e `-Wunreachable-code` non hanno equivalente GCC e restano clang-only. Il preset portabile `portable` (`CMakePresets.json`) è la baseline non-macOS: toolchain GCC risolta dal PATH, `-Werror` attivo sul first-party C, nessun path macOS-specifico. Il codice first-party è verificato pulito sotto GCC 15.2.0 (Homebrew, macOS) con il set strict e `-Werror` (B05, 2026-08-16); la verifica completa del layer C++/gRPC richiede una toolchain con gRPC nativo (Linux/CI), vedi description del preset.

## 3. Sanitizer per i test

I target di test (B08 unit, B09 integration) compilano una variante sanitizzata con:

```
-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all
```

`-fno-sanitize-recover=all` rende fatale il primo errore (Jidoka: la linea si ferma al primo difetto, niente report a raffica).

### 3.1 Verifica sul campo (Genchi Genbutsu, macOS 26.5.2 arm64)

- **Homebrew clang 18.1.8, ASan: rotto su questa macchina.** Il runtime ASan di LLVM 18 va in deadlock all'avvio del processo, anche per `int main(void){ return 0; }`. Causa (dallo stack di `sample`): `wrap_malloc_default_zone` viene chiamato durante l'init di libSystem, rientra in `AsanInitInternal`/`InitializeShadowMemory`, che alloca di nuovo via `dyld_shared_cache_iterate_text_swift`, e resta in spin su `StaticSpinMutex::LockSlow`. È un deadlock di inizializzazione ricorsivo, verificato e riproducibile.
- **Apple clang 21.0.0 di sistema, ASan+UBSan: funziona.** Verificato che intercetta heap-buffer-overflow, stack-buffer-overflow, use-after-free e signed integer overflow. Nota metodologica: con `-O1` alcuni accessi fuori limite spariscono dal binario perché il compilatore elimina gli store morti, quindi il test deve leggere il valore scritto, altrimenti quel codice non esiste nel binario.
- **UBSan: funziona sia su Homebrew clang 18 sia su Apple clang.** Intercetta il signed overflow e abortisce con `-fno-sanitize-recover=all` (exit 134).

Conseguenza operativa: su questa macchina la variante sanitizzata si compila con **Apple clang di sistema** (`/usr/bin/clang`), non con il clang Homebrew 18. Il preset portabile (B05) deve riverificare il runtime sanitizer quando cambia toolchain o sistema operativo. La scelta del compilatore per i sanitizer è indipendente dal compilatore di produzione del dominio.

LeakSanitizer non è disponibile su macOS (è una feature Linux): il rilevamento delle leak è fuori scope per il target macOS. La memoria si copre con ASan per gli errori di accesso e con la revisione umana per le leak residue.

## 4. Convenzioni del dominio C

### 4.1 Naming

- Snake_case ovunque. Prefisso di dominio `geo_` per funzioni e tipi pubblici: `geo_point_create`, `geo_figure_translate`.
- Tipi: `typedef struct geo_point { ... } geo_point;`. **Non usare il suffisso `_t`**: POSIX riserva gli identificatori che terminano in `_t`, e questo progetto dichiara la portabilità come vincolo.
- Costanti ed enumerazioni in UPPER_SNAKE: `GEO_MAX_NAME_LEN`, `GEO_ERR_INVALID_ARG`.
- Helper non pubblici: `static` dentro il `.c`, non esportati nell'header.

### 4.2 Struttura file

- Un modulo è una coppia `geo_<modulo>.h` + `geo_<modulo>.c`.
- Il `.c` include per primo il proprio `.h`: così un header non self-sufficient salta fuori alla compilazione, e `-Wmissing-prototypes` fa rispettare la regola.
- Gli header sono self-contained (includono ciò che usano) e usano include guard `GEO_<MODULO>_H`, non `#pragma once`.
- L'header pubblico documenta il contratto: ownership, precondizioni, codici di errore possibili.

### 4.3 Error handling (pattern idiomatico C11)

Il dominio usa un enum di stato più parametri di uscita. Il valore di ritorno non trasporta mai sia i dati sia l'errore.

```c
typedef enum geo_status {
    GEO_OK = 0,
    GEO_ERR_INVALID_ARG,
    GEO_ERR_NOMEM,
    /* ... altri errori di dominio da A07 */
} geo_status;

geo_status geo_point_create(double x, double y, double z, geo_point *out);
```

Regole:

- Successo è `GEO_OK`; ogni fallimento è un codice esplicito.
- La validazione avviene ai confini (API pubblica): `NULL`, `NaN`, fuori range diventano `GEO_ERR_INVALID_ARG`. Le funzioni interne assumono input validi e usano `assert()` per gli invarianti in debug (QDR: valida dove entrano dati che non controlli, non a ogni funzione).
- Ownership esplicita e appaiata nel modulo: chi alloca libera (es. `geo_point_create` / `geo_point_destroy`). Il trasferimento di ownership è scritto nell'header.
- Nessun guasto silenziato: gli errori risalgono come codici e l'adapter C++ li mappa in status gRPC (E11/E12).
- `errno` solo al confine delle chiamate POSIX, mai per gli errori di dominio.

## 5. Escluso

- **Estensioni GNU**: escluse via `-std=c11` (non `gnu11`). `typeof`, statement expression e `__attribute__` non si usano nel codice first-party. L'amalgamation SQLite vendored ne usa internamente, ma è fuori dal perimetro strict.
- **VLA (variable-length array)**: vietati, con `-Wvla -Werror`. Rischio di stack overflow.
- **C17**: non si usa, è solo defect-fix su C11. **C23**: escluso per maturità disomogenea delle toolchain.
- **`<threads.h>`**: non disponibile su macOS. Se serve threading si usa POSIX `pthreads`.
- **`#pragma once`**: non al posto degli include guard.
- **Ammessi** (idiomatici C99/C11): designated initializer, `restrict`, `_Generic`, flexible array member.

## 6. Stato della verifica

- [x] Set completo dei flag strict compilato su un file C11 conforme con `-Werror` (clang 18.1.8, 2026-08-15).
- [x] `-Wvla` e `-Wconversion` verificati attivi: rifiutano i costrutti vietati.
- [x] UBSan su Homebrew clang 18 e su Apple clang: rileva signed overflow, abort con `-fno-sanitize-recover=all`.
- [x] ASan di Homebrew clang 18: deadlock all'avvio, non utilizzabile su questa macchina.
- [x] ASan+UBSan su Apple clang 21: rileva heap OOB, stack OOB, UAF e signed overflow.
