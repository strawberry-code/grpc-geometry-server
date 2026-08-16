# Matrice requisito-test (A16)

Artefatto del nodo A16. Consuma le decisioni A02 (casi d'uso UC-01..19), A15 (casi ostili M/P/O e invarianti X), A07 (errori di dominio), A09 (ownership), A10 (lifecycle credenziali), A14 (piramide TDD). Il nodo G08 la usa come lista di controllo della copertura prima del sealing.

## Come leggere la matrice

- **Livello**: unit, contract, integration come da piramide A14, cioè le etichette ctest. Il contract repository su SQLite (D14) vive in `test/unit` con etichetta `contract`; il contract protobuf e mapping (E11/E13) vive in `test/integration` come C++ senza server.
- **Suite**: nome del target ctest, con tra parentesi il nodo che la dimensiona.
- **Stato**: verificato eseguendo `ctest` nei preset `macos-debug` e `test-sanitized` il 2026-08-16. Esito: 32/32 verdi in entrambi i preset.

| Stato | Significato |
|---|---|
| verde | suite presente e passante (verificato con ctest) |
| rosso | suite presente ma fallente |
| gap | requisito senza test di esercizio |
| design | vincolo di contratto che un singolo test non prova da solo (A15) |
| fuori | dichiarato fuori MVP |

I nomi delle suite fanno riferimento ai target reali: `unit_*` e `contract_*` in `test/unit`, `integration_*` in `test/integration`. Lo stato di ogni suite è verde; dove il requisito chiede una prova che oggi non esiste, la riga lo dichiara `gap` invece di assumere una copertura.

## 1. Casi d'uso (A02)

| Requisito | Test che lo coprono | Livello | Stato |
|---|---|---|---|
| UC-01 Registrazione (riuscita: id opaco, hash PHC, mai password in chiaro; negata: duplicato ALREADY_EXISTS, schema non valido, payload mancante) | unit_auth_register (F05), unit_auth_username (F01), unit_auth_hash (F03), contract_auth (E08), integration_geo_flow (E14) | unit + contract + integration | verde |
| UC-02 Login e token (riuscito: token opaco hex 64, id risolto; negato: password errata e username inesistente indistinguibili, token non valido rifiutato) | unit_auth_session (F07), unit_auth_hash (F03), contract_auth (E08), integration_geo_flow (E14) | unit + contract + integration | verde |
| UC-03 Creare un punto (coordinate finite, id assegnato, persistito, owner) | unit_points_create (C03), unit_point_coord (C01), contract_coords (E02), integration_geo_flow (E14) | unit + contract + integration | verde |
| UC-04 Spostare un punto (in place, id e owner preservati; negato: id inesistente, coordinate non finite, punto altrui) | unit_points_move (C05), integration_geo_flow (MovePoint, E14) | unit + integration | verde |
| UC-05 Rimuovere un punto (rimozione protetta se referenziato, A04; negato: id inesistente) | unit_points_delete (C07), integration_geo_flow (DeletePoint protetto, E14) | unit + integration | verde |
| UC-06 Leggere un punto | Nessuna RPC dedicata nel MVP (decisione A02, E10): lo stato si legge dalle risposte delle mutazioni e dal flusso di calcolo. integration_geo_flow verifica lo stato letto dalla risposta di Create/Move. | integration | verde (copertura indiretta) |
| UC-07 Creare una figura (id, owner, label; negato: metadati non validi, payload mancante) | unit_figures_create (C09), contract_figures (E04), integration_geo_flow (E14) | unit + contract + integration | verde |
| UC-08 Aggiungere una faccia (vertici esistenti orientati, topologia valida; negato: punto inesistente, degenere, topologia invalida, figura altrui) | unit_faces_add (C11), unit_topology (C13), contract_figures (E04), integration_geo_flow (E14) | unit + contract + integration | verde |
| UC-09 Aggiornare una figura (via spostamento punti UC-04 e colori UC-14/15) | unit_points_move (C05), unit_colors (C19), store_figure_sqlite (D07) | unit + contract | verde |
| UC-10 Eliminare una figura | Nessuna RPC di eliminazione figura nel grafo né nel proto (verificato: manca `DeleteFigure`). Lo store ha `geo_store_figure_delete` (contract_store), ma nessun servizio la espone. | - | gap (noto da A02) |
| UC-11 Leggere o elencare figure | Nessuna RPC dedicata nel MVP (decisione A02, E10): lo stato si ottiene dal flusso di calcolo e dalle risposte delle mutazioni. | integration | verde (copertura indiretta) |
| UC-12 Calcolare l'area (figura valida; negato: degenere, topologia invalida, id mancante) | unit_area (C17), unit_geo_flow (F13), integration_geo_flow (E14) | unit + integration | verde |
| UC-13 Calcolare il volume (solido chiuso; negato: figura piana VOLUME_NOT_COMPUTABLE, degenere, topologia invalida, id mancante) | unit_volume (C15), unit_geo_flow (F13), integration_geo_flow (E14) | unit + integration | verde |
| UC-14 Assegnare colore di figura (A08: presente vs assente, nero distinto; negato: canale fuori range) | unit_colors (C19), contract_colors (E06), integration_geo_flow (E14) | unit + contract + integration | verde |
| UC-15 Assegnare colore di faccia, override che prevale (A08) | unit_colors (C19), contract_colors (E06), store_faces_colors_sqlite (D09), integration_geo_flow (E14) | unit + contract + integration | verde |
| UC-16 Accesso non autenticato negato (UNAUTHENTICATED, nessuna operazione eseguita) | unit_auth_guard (F09), integration_geo_flow (RPC senza token, E14) | unit + integration | verde |
| UC-17 Isolamento ownership (NOT_FOUND uniforme anti-enumerazione, nessun side effect) | unit_owner_guard (F11), unit_points_move (C05), integration_geo_flow (bob su figura di alice, E14) | unit + integration | verde |
| UC-18 Persistenza e riavvio (utenti e figure dopo riavvio; rollback su scrittura fallita; conflitto su versione obsoleta) | contract_store (D02), contract_store_sqlite (D14), store_point_sqlite (D04/D05), store_figure_sqlite (D06/D07), store_transactions_sqlite (D10/D11), store_conflict_sqlite (D12/D13) | contract | verde |
| UC-19 Errori di dominio come status gRPC (mapping A07, messaggio sicuro) | contract_status (E11/E12), integration_geo_flow (mapping sul filo, E14) | contract + integration | verde |

## 2. Casi ostili (A15)

### M · Maliziosi

| Requisito | Test che lo coprono | Livello | Stato |
|---|---|---|---|
| M1.1 Coordinate non finite su creazione/spostamento | unit_point_coord (C01), unit_points_create (C03), unit_points_move (C05), contract_coords (E02) | unit + contract | verde |
| M1.2 Overflow intermedio al confine di area/volume | solo mapping: contract_status (E11/E12) copre GEO_ERR_OVERFLOW -> OUT_OF_RANGE. Nessun test esercita la produzione dell'overflow da un calcolo reale. | contract | gap |
| M1.3 Label vuota, NULL o oltre 64 | unit_figures_create (C09), contract_figures (E04) | unit + contract | verde |
| M1.4 Username fuori charset o lunghezza [3,32] | unit_auth_username (F01), contract_auth (E08) | unit + contract | verde |
| M1.5 Password fuori [8,128] byte, contenuto mai ispezionato | unit_auth_hash (F03), contract_auth (E08) | unit + contract | verde |
| M1.6 Canale colore fuori [0,255] | contract_colors (E06) (validazione al confine adapter, A08), unit_colors (C19) | unit + contract | verde |
| M1.7 Faccia con vertex_count fuori [3,4], vertice duplicato o riferimento inesistente | unit_faces_add (C11), contract_figures (E04) | unit + contract | verde |
| M1.8 Puntatore NULL ai confini C | tutta la serie C: test_*_rifiuta_input_null / rifiuta_servizio_null / rifiuta_out_null in unit_point_coord, unit_points_create/move/delete, unit_figures_create, unit_faces_add, unit_topology, unit_volume, unit_area, unit_colors | unit | verde |
| M1.9 Cap globale di dimensione messaggio | fuori MVP (hardening, A15). I cap per-risorsa (M1.3-1.7) sono coperti. | - | fuori |
| M2.1 IDOR, id altrui vs id inesistente identici | unit_owner_guard (F11, confronto esplicito), integration_geo_flow (E14) | unit + integration | verde |
| M2.2 Enumerazione username alla registrazione (ALREADY_EXISTS) | unit_auth_register (F05), contract_auth (E08), integration_geo_flow (E14) | unit + contract + integration | verde |
| M2.3 Enumerazione username al login (UNAUTHENTICATED uniforme) | unit_auth_session (F07), contract_auth (E08), integration_geo_flow (E14) | unit + contract + integration | verde |
| M2.4 Timing side-channel sul confronto password | vincolo di design (CRYPTO_memcmp, A10). unit_auth_hash (F03) verifica il round-trip del derivato, non il tempo costante. | unit | design |
| M3.1 Brute-force e credential stuffing | unit_auth_hash (F03, costo hash e iterazioni configurabili). Rate-limiting e lockout fuori MVP (A10). | unit | verde + fuori |
| M3.2 Token assente, malformato, non valido o scaduto | unit_auth_guard (F09), unit_auth_session (F07), integration_geo_flow (E14) | unit + integration | verde |
| M3.3 Token rubato riusato fino a TTL o riavvio | limite dichiarato (A10): unit_auth_session (F07) copre la scadenza, non la revoca. | unit | verde (limite dichiarato) |
| M3.4 Registrazione doppia dello stesso username | unit_auth_register (F05), contract_store (D02, user duplicato) | unit + contract | verde |
| M4.1 Utente A muta o calcola su risorse di B | unit_owner_guard (F11), unit_points_move (C05, punto altrui), integration_geo_flow (E14) | unit + integration | verde |
| M4.2 Invariante figura-punto (A non referenzia punti di B) | unit_owner_guard (F11), unit_faces_add (C11, punti altrui) | unit | verde |
| M4.3 Ordine anti-enumerazione (ownership prima della validazione) | unit_points_move (C05, test_move_ordine_anti_enumerazione), unit_owner_guard (F11, ordine guardia prima della validazione) | unit | verde |
| M5.1 SQL injection nel mapping SQLite | vincolo di design (prepared statement, A15): le suite store_*_sqlite e contract_store esercitano il mapping, nessun test di injection esplicito. | contract | design |
| M5.2 Log injection, input con caratteri di controllo nei log | policy di A07 (messaggi fissi, valore grezzo mai nei log): ispezione, nessun test dedicato. | - | design |
| M6.1 Registro punti o figure pieno (GEO_POINTS_MAX/GEO_FIGURES_MAX 1024) | solo mapping: contract_status (E11/E12) copre GEO_ERR_CAPACITY -> RESOURCE_EXHAUSTED. Il cap facce (GEO_FACES_PER_FIGURE_MAX) è coperto da unit_faces_add (C11). Nessun test riempie il registro punti o figure fino al cap. | contract | gap |
| M6.2 Store SQLite pieno (SQLITE_FULL) | nessun test. Vincolo di design del ramo D (mapping su GEO_ERR_CAPACITY). | contract | gap (design) |
| M6.3 Calcolo su figura al limite dei cap | unit_faces_add (C11, cap facce), unit_figures_create (C09, cap figura dichiarato). I cap contengono la crescita. | unit | verde |

### P · Patologici

| Requisito | Test che lo coprono | Livello | Stato |
|---|---|---|---|
| P1.1 Id inesistente su lettura, mutazione o calcolo | unit_points_move (C05), unit_points_delete (C07), unit_figures_create (C09), unit_colors (C19), unit_volume (C15), unit_area (C17), unit_geo_flow (F13), contract_store (D02), store_point_sqlite (D04), store_figure_sqlite (D06), contract_store_sqlite (D14) | unit + contract | verde |
| P3.1 Aggiornamento o cancellazione con versione obsoleta (CONFLICT) | contract_store (D02), store_point_sqlite (D04), store_figure_sqlite (D06), store_conflict_sqlite (D12) | contract | verde |
| P3.2 Due client concorrenti sulla stessa risorsa | store_conflict_sqlite (D12, concorrenza a due handle) | contract | verde |
| P4.1 Volume su figura piana aperta (triangolo) | unit_volume (C15, test_volume_triangolo_non_calcolabile), unit_geo_flow (F13), integration_geo_flow (E14, FAILED_PRECONDITION) | unit + integration | verde |
| P4.2 Area o volume su topologia invalida | unit_topology (C13), unit_area (C17), unit_volume (C15), unit_geo_flow (F13) | unit | verde |
| P5.1 Triangolo collineare, vertici coincidenti, faccia di area zero | unit_topology (C13), unit_faces_add (C11), contract_figures (E04) | unit + contract | verde |
| P5.2 Tetraedro complanare, figura vuota | unit_topology (C13, figura vuota), unit_volume (C15, figura vuota) | unit | verde |
| P5.3 Figura degenere dopo spostamento (nessuna riconvalida topologica) | unit_volume (C15, faccia degenere), unit_area (C17, faccia degenere) | unit | verde |
| P7.1 Riavvio con DB integro | store_point_sqlite (D04, persistenza attraverso riapertura), store_figure_sqlite (D06), store_faces_colors_sqlite (D09), store_transactions_sqlite (D10). Il riavvio del processo server vero resta a G01/G02. | contract | verde |
| P7.2 Scrittura fallita a metà transazione | store_transactions_sqlite (D10/D11, rollback atomico) | contract | verde |
| P7.3 Riavvio invalida i token | comportamento documentato (A10), token non persistiti: unit_auth_session (F07) copre la scadenza, nessun test di "riavvio processo" esplicito. | unit | verde (limite dichiarato) |
| P7.4 DB corrotto all'avvio | fuori MVP (hardening, A15). | - | fuori |

### O · Operativi

| Requisito | Test che lo coprono | Livello | Stato |
|---|---|---|---|
| O1.1 Client disconnesso a metà mutazione o calcolo | store_transactions_sqlite (D10/D11, atomicità e rollback) | contract | verde |
| O3.1 Token oltre il TTL di 24h | unit_auth_session (F07, token scaduto rifiutato a ogni uso), unit_auth_guard (F09, token scaduto) | unit | verde |
| O4.1 Client concorrenti su risorse separate | unit_owner_guard (F11, risorse B indipendenti da A). La concorrenza reale su file è coperta da store_conflict_sqlite (D12). | unit + contract | verde |
| O4.2 Client concorrenti sulla stessa risorsa | store_conflict_sqlite (D12), vedi P3.2 | contract | verde |
| O4.3 Registrazioni concorrenti dello stesso username | unit_auth_register (F05), contract_store (D02, user duplicato). La concorrenza reale di due registrazioni simultanee non ha un test dedicato. | unit + contract | verde (parziale) |

## 3. Invarianti trasversali (A15)

| Invariante | Test che lo coprono | Livello | Stato |
|---|---|---|---|
| X1 Messaggio sicuro (nessun dettaglio interno al client) | contract_status (E11/E12, allowlist dei messaggi) | contract | verde |
| X2 Ordine anti-enumerazione (auth, ownership, validazione, mutazione) | unit_owner_guard (F11), unit_points_move (C05), contract_status (collasso FOREIGN_OWNER su NOT_FOUND) | unit + contract | verde |
| X3 Fail-secure (nessun side effect su errore) | unit_owner_guard (F11, nessun effetto collaterale), store_conflict_sqlite (D12, stato intatto su conflitto), store_transactions_sqlite (D10, rollback atomico) | unit + contract | verde |
| X4 Doppia verifica di accesso (auth al confine F10, ownership nel servizio F12) | unit_auth_guard (F09) + unit_owner_guard (F11), integration_geo_flow (entrambe sul filo) | unit + integration | verde |

## 4. Vincoli di design (A06-A10, A13, A14)

| Vincolo | Test che lo coprono | Livello | Stato |
|---|---|---|---|
| A06 Precisione: double IEEE 754, GEO_EPS=1e-12 relativo, fascia \|coord\|<=1e100, confronto atol=rtol=1e-12 | unit_point_coord (C01, fascia 1e100), contract_coords (E02, fascia), unit_volume (C15) e unit_area (C17, invarianti di scala, tolleranza), integration_geo_flow (Near 1e-9 sul filo) | unit + contract + integration | verde |
| A07 Catalogo errori geo_status e mapping gRPC | contract_status (E11/E12, tabella completa e collasso), integration_geo_flow (mapping sul filo) | contract + integration | verde |
| A08 Colori RGB 8 bit, presenza distinta da valore, precedenza faccia su figura | unit_colors (C19), contract_colors (E06), store_faces_colors_sqlite (D09), integration_geo_flow (E14) | unit + contract + integration | verde |
| A09 Ownership: owner_id immutabile, due livelli, collasso NOT_FOUND | unit_owner_guard (F11), unit_points_move (C05), contract_status (collasso), integration_geo_flow (E14) | unit + contract + integration | verde |
| A10 Lifecycle credenziali: schema username/password, PBKDF2, PHC, token opaco TTL 24h | unit_auth_username (F01), unit_auth_hash (F03), unit_auth_register (F05), unit_auth_session (F07), unit_auth_guard (F09), contract_auth (E08), integration_geo_flow (E14) | unit + contract + integration | verde |
| A13 Dipendenze: proto3, mai editions, surface RPC stabile | contract_proto_compat (E13, package, campi, RPC, forward compat) | contract | verde |
| A14 Piramide: 3 livelli, etichette ctest, budget temporali | etichette ctest verificate: 17 unit + 13 contract + 2 integration. Budget <3s/<8s/<30s rispettati in `macos-debug` (suite totale 1.2s) e `test-sanitized` (2.7s). | tutte | verde |

## 5. Gap di copertura

Requisiti decisi senza un test di esercizio che li provi oggi.

| Requisito | Natura del gap | Azione suggerita |
|---|---|---|
| UC-10 Eliminare una figura | Nessuna RPC `DeleteFigure` nel proto né nel servizio. Lo store ha `geo_store_figure_delete` ma nessun servizio la espone. | Decisione di governance: aggiungere un nodo di rimozione figura (test+implementazione, messaggi E05/E10) oppure dichiarare esplicitamente fuori MVP. Già segnalato in A02 con fog. |
| M1.2 Overflow intermedio al confine di area/volume | Solo il mapping E11/E12 è testato. Nessun test costruisce una figura con coordinate grandi (entro 1e100) che produca `GEO_ERR_OVERFLOW` in area o volume. | Test unit C15/C17 con coordinate al limite della fascia (es. 1e100 su un solido grande) e confronto con OUT_OF_RANGE sul filo. |
| M6.1 Registro punti o figure pieno | Solo il mapping è testato. Nessun test riempie 1024 punti o 1024 figure per scatenare `GEO_ERR_CAPACITY`. Il cap facce è coperto, i cap registro no. | Test unit di riempimento oltre GEO_POINTS_MAX e GEO_FIGURES_MAX (loop fino al cap, poi creazione rifiutata). |
| M6.2 Store SQLite pieno (SQLITE_FULL) | Nessun test. Vincolo di design del ramo D: il mapping deve tradurre SQLITE_FULL su GEO_ERR_CAPACITY. | Fault injection nel mapping SQLite (impossibile da simulare con DB in-memory; da dichiarare nel ramo D). |
| M2.4, M5.1, M5.2 | Vincoli di design non direttamente testabili: confronto a tempo costante, prepared statement, log senza valore grezzo. | La matrice li traccia come requisiti di contratto dei rami D e F; la garanzia sta nell'implementazione, non in un test. |

## 6. Test senza requisito diretto

| Suite | Nota |
|---|---|
| integration_smoke (B09) | Prova l'infrastruttura del harness integration (canale READY su localhost), non un requisito di dominio. È la prova che il target integration compila e si collega; G08 la usa come proof di infrastruttura. |
| contract_proto_compat (E13) | Vincolo di A13/E01 (proto3, surface stabile), non un caso d'uso: verifica il contratto di compatibilità del protobuf. Tracciato in sezione 4. |

## 7. Come G08 consuma la matrice

Prima del sealing, G08 verifica su questa matrice:

1. Ogni requisito MVP (UC-01..19 esclusi UC-06/UC-11 per decisione A02, casi M/P/O a priorità MVP, invarianti X, vincoli A06-A10/A13) ha una riga con stato verde oppure un gap dichiarato con azione.
2. Le suite citate esistono e passano: `ctest` in `macos-debug` e `test-sanitized`, 32/32 verdi.
3. I gap dichiarati (UC-10, M1.2, M6.1, M6.2) sono o chiusi da nuovi test o esplicitamente dichiarati fuori scope nel ticket del nodo che li prende in carico.
4. La distribuzione della piramide è dichiarata: 17 unit, 13 contract, 2 integration per suite; il numero di asserzioni è concentrato nelle suite contract (mapping SQLite) e nella integration_geo_flow.

## Verifica sul campo (2026-08-16)

- `ctest` in `build/macos-debug`: 32/32 passati, 0 falliti. Label: unit 0.14s (17), contract 0.50s (13), integration 0.48s (2), totale 1.2s.
- `ctest` in `build/test-sanitized`: 32/32 passati, 0 falliti. Label: unit 0.93s, contract 1.10s, integration 0.58s, totale 2.7s.
- I target citati esistono e passano: tutti i file in `test/unit` e `test/integration` sono stati letti e le funzioni di test verificate nei sorgenti.
- La surface RPC è stata verificata in `proto/geometry/v1/*.proto`: nessuna `DeleteFigure`, nessuna lettura dedicata; coerente con la sezione gap.
