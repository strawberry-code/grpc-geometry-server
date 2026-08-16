"""Disegno iniziale

Si esegue con:  atlas exec .atlas/scripts/001-disegno-iniziale.py

Lo script gira dentro una sola transazione: se qualcosa non torna, il grafo resta
com'era. Alla chiusura la forma viene validata (id unici, archi risolti, niente cicli).
"""
from core import mutate


def run(g):
    # Atlas crea il ramo A insieme al grafo; qui lo usiamo per studio e requisiti.
    mutate.add_branch(g, "B", "Build e test", "#0f766e")
    mutate.add_branch(g, "C", "Dominio geometrico", "#b45309")
    mutate.add_branch(g, "D", "Persistenza", "#7c3aed")
    mutate.add_branch(g, "E", "Contratto gRPC", "#0369a1")
    mutate.add_branch(g, "F", "Sicurezza e integrazione", "#be123c")
    mutate.add_branch(g, "G", "Sealing", "#475569")

    nodes = [
        ("A01", "A", "grilling", "HITL", "Fissare destinazione MVP", "Definire il risultato minimo, gli utenti destinatari e ciò che il primo rilascio deve dimostrare. La risposta elenca anche ciò che non deve entrare nel MVP.", ()),
        ("A02", "A", "grilling", "HITL", "Elencare casi d'uso", "Elencare le azioni utente osservabili: registrazione, login, gestione figure, punti, colori e calcoli. Ogni caso d'uso deve avere un esito riuscito e uno negato.", ("A01",)),
        ("A03", "A", "grilling", "HITL", "Scegliere figure iniziali", "Stabilire l'insieme minimo di figure 3D, con prerequisiti topologici chiari. Le altre figure restano esplicitamente fuori scope.", ("A01",)),
        ("A04", "A", "grilling", "HITL", "Decidere proprietà dei punti", "Stabilire se un punto appartiene a una sola figura o può essere condiviso, e cosa accade quando viene rimosso.", ("A03",)),
        ("A05", "A", "grilling", "HITL", "Scegliere calcoli MVP", "Stabilire quali caratteristiche sono obbligatorie, almeno volume e area, e quali sono rinviate.", ("A03",)),
        ("A06", "A", "grilling", "HITL", "Fissare precisione geometrica", "Scegliere rappresentazione numerica, tolleranza e comportamento per coordinate non finite o risultati instabili.", ("A05",)),
        ("A07", "A", "grilling", "HITL", "Definire errori di dominio", "Nominare gli errori osservabili per input invalido, topologia invalida, assenza di risorsa e conflitto di modifica.", ("A02", "A05")),
        ("A08", "A", "grilling", "HITL", "Definire colori", "Stabilire formato colore, colore della figura, colore della faccia e precedenza quando sono entrambi presenti.", ("A03",)),
        ("A09", "A", "grilling", "HITL", "Definire ownership", "Stabilire chi possiede una figura, quali operazioni può svolgere il proprietario e se esiste un amministratore nel MVP.", ("A02",)),
        ("A10", "A", "grilling", "HITL", "Definire lifecycle credenziali", "Stabilire requisiti minimi per username e password, inclusi duplicati, password errata e dati mancanti.", ("A02",)),
        ("A11", "A", "research", "AFK", "Verificare gRPC per puro C", "Verificare su documentazione corrente API, generazione stub, toolchain e limiti del server gRPC in puro C. La risposta cita le fonti lette.", ("A01",)),
        ("A12", "A", "research", "AFK", "Verificare SQLite portabile", "Verificare API SQLite, strategie di collegamento e vincoli rilevanti per macOS e altri sistemi. La risposta cita le fonti lette.", ("A01",)),
        ("A13", "A", "grilling", "HITL", "Autorizzare dipendenze", "Scegliere esplicitamente dipendenze, versioni e modalità di acquisizione per gRPC, protobuf, SQLite e framework di test.", ("A11", "A12")),
        ("A14", "A", "grilling", "HITL", "Definire piramide TDD", "Definire quali regole appartengono a test unitari, di contratto e di integrazione, con tempi di esecuzione attesi.", ("A13",)),
        ("A15", "A", "grilling", "HITL", "Definire casi ostili", "Definire la matrice minima di input non valido, autorizzazione negata, duplicati, concorrenza e persistenza fallita che ogni livello deve coprire.", ("A07", "A09", "A10", "A14")),
        ("A16", "A", "task", "AFK", "Scrivere matrice requisito-test", "Creare una matrice tracciabile che associ ogni requisito deciso a uno o più test futuri e al relativo livello di prova.", ("A02", "A03", "A04", "A05", "A06", "A07", "A08", "A09", "A10", "A14", "A15")),

        ("B01", "B", "task", "AFK", "Fissare standard C", "Definire standard C, warning trattati come errori e policy per codice portabile.", ("A13",)),
        ("B02", "B", "task", "AFK", "Definire layout sorgenti", "Definire cartelle minime per libreria dominio, adattatori, server, proto e test, senza introdurre livelli non necessari.", ("B01",)),
        ("B03", "B", "task", "AFK", "Definire progetto CMake", "Definire la configurazione CMake minima e i target senza ancora implementare la logica applicativa.", ("B01", "B02")),
        ("B04", "B", "task", "AFK", "Definire preset macOS", "Definire un preset Clang per macOS con build ripetibile da riga di comando.", ("B03",)),
        ("B05", "B", "task", "AFK", "Definire preset portabile", "Definire un preset base che espliciti ciò che dovrà restare compatibile su altri sistemi.", ("B03",)),
        ("B06", "B", "task", "AFK", "Definire target dominio", "Definire il target della libreria del dominio, separato da trasporto e persistenza.", ("B03",)),
        ("B07", "B", "task", "AFK", "Definire target server", "Definire il target del processo server e i suoi confini di collegamento.", ("B03",)),
        ("B08", "B", "task", "AFK", "Definire target unit test", "Definire il target per test rapidi e isolati del dominio.", ("B03", "A14")),
        ("B09", "B", "task", "AFK", "Definire target integration test", "Definire il target per test gRPC contro un server avviato localmente.", ("B03", "A14")),
        ("B10", "B", "task", "AFK", "Definire check statici", "Definire i controlli minimi su warning, formattazione e analisi statica disponibili sulla toolchain macOS.", ("B01",)),
        ("B11", "B", "task", "AFK", "Provare build pulita macOS", "Eseguire una build da directory pulita e registrare il comando ripetibile e l'esito verificato.", ("B04", "B06", "B07")),
        ("B12", "B", "task", "AFK", "Provare runner test macOS", "Eseguire il comando locale dei test e verificare che distingua unitari e integrazione.", ("B08", "B09")),

        ("C01", "C", "task", "AFK", "Test coordinate finite", "Scrivere test per accettare coordinate finite e rifiutare NaN e infinito al confine del dominio.", ("A06", "B08")),
        ("C02", "C", "task", "AFK", "Implementare coordinate 3D", "Implementare il value object minimo che fa passare esclusivamente i test delle coordinate.", ("C01",)),
        ("C03", "C", "task", "AFK", "Test creazione punto", "Scrivere test per assegnazione identificatore e coordinate di un punto nuovo.", ("A04", "C02")),
        ("C04", "C", "task", "AFK", "Implementare creazione punto", "Implementare la creazione punto limitandosi ai comportamenti coperti dai test.", ("C03",)),
        ("C05", "C", "task", "AFK", "Test spostamento punto", "Scrivere test per spostare un punto e rifiutare coordinate non valide.", ("C04",)),
        ("C06", "C", "task", "AFK", "Implementare spostamento punto", "Implementare lo spostamento punto facendo passare i test esistenti.", ("C05",)),
        ("C07", "C", "task", "AFK", "Test rimozione punto", "Scrivere test per rimuovere un punto e per rifiutare l'identificatore assente.", ("A04", "C04")),
        ("C08", "C", "task", "AFK", "Implementare rimozione punto", "Implementare la rimozione punto senza effetti collaterali non specificati.", ("C07",)),
        ("C09", "C", "task", "AFK", "Test creazione figura", "Scrivere test per creare una figura con metadati e proprietario.", ("A03", "A09", "B08")),
        ("C10", "C", "task", "AFK", "Implementare creazione figura", "Implementare la creazione figura richiesta dai test.", ("C09",)),
        ("C11", "C", "task", "AFK", "Test faccia orientata", "Scrivere test per facce con vertici validi e per riferimenti a punti inesistenti.", ("A03", "C04", "C10")),
        ("C12", "C", "task", "AFK", "Implementare faccia orientata", "Implementare il modello minimo della faccia per soddisfare i test.", ("C11",)),
        ("C13", "C", "task", "AFK", "Test topologia degenere", "Scrivere test per figure degeneri, facce non chiuse e volume non calcolabile.", ("A07", "C12")),
        ("C14", "C", "task", "AFK", "Implementare validazione topologica", "Implementare soltanto le verifiche topologiche espresse dai test.", ("C13",)),
        ("C15", "C", "task", "AFK", "Test volume noto", "Scrivere test con solidi di volume noto e con una figura per cui il volume deve fallire.", ("A05", "C14")),
        ("C16", "C", "task", "AFK", "Implementare volume", "Implementare il calcolo volume che soddisfa gli esempi noti e i casi invalidi.", ("C15",)),
        ("C17", "C", "task", "AFK", "Test area nota", "Scrivere test con figure di area superficiale nota e casi topologici non validi.", ("A05", "C14")),
        ("C18", "C", "task", "AFK", "Implementare area", "Implementare il calcolo area richiesto dai test.", ("C17",)),
        ("C19", "C", "task", "AFK", "Test precedenza colori", "Scrivere test per colore di figura, override per faccia e formato colore non valido.", ("A08", "C12")),
        ("C20", "C", "task", "AFK", "Implementare colori", "Implementare l'assegnazione colori limitata alla semantica testata.", ("C19",)),

        ("D01", "D", "task", "AFK", "Definire porta repository", "Definire l'interfaccia piccola per salvare e caricare utenti e figure senza dipendere da SQLite.", ("A09", "A13", "B06")),
        ("D02", "D", "task", "AFK", "Test fake repository", "Scrivere test di contratto comuni che ogni implementazione repository dovrà soddisfare.", ("A14", "D01")),
        ("D03", "D", "task", "AFK", "Implementare fake repository", "Implementare una variante in memoria che faccia passare il contratto e abiliti test veloci.", ("D02",)),
        ("D04", "D", "task", "AFK", "Test mapping punto", "Scrivere test di round-trip per identificatore e coordinate punto.", ("C04", "D02", "D03")),
        ("D05", "D", "task", "AFK", "Definire mapping punto SQLite", "Definire lo schema e il mapping SQLite minimi richiesti dai test dei punti.", ("A12", "D04")),
        ("D06", "D", "task", "AFK", "Test mapping figura", "Scrivere test di round-trip per metadati, ownership e riferimenti della figura.", ("C10", "D03")),
        ("D07", "D", "task", "AFK", "Definire mapping figura SQLite", "Definire lo schema e il mapping SQLite minimi richiesti dai test delle figure.", ("D06", "D05")),
        ("D08", "D", "task", "AFK", "Test mapping facce e colori", "Scrivere test di round-trip per facce e colori, comprese le precedenze.", ("C20", "D03")),
        ("D09", "D", "task", "AFK", "Definire mapping facce SQLite", "Definire lo schema e il mapping SQLite minimi richiesti dai test di facce e colori.", ("D08", "D07")),
        ("D10", "D", "task", "AFK", "Test rollback transazione", "Scrivere test che una scrittura parziale o fallita non lasci una figura persistita a metà.", ("A15", "D03", "D09")),
        ("D11", "D", "task", "AFK", "Implementare transazioni SQLite", "Implementare transazioni e rollback nella variante SQLite fino a far passare i test.", ("D10",)),
        ("D12", "D", "task", "AFK", "Test conflitto modifica", "Scrivere test per aggiornamenti concorrenti o obsoleti sullo stesso punto o figura.", ("A15", "D03")),
        ("D13", "D", "task", "AFK", "Implementare controllo conflitto", "Implementare la strategia scelta per individuare e riportare il conflitto testato.", ("D12",)),
        ("D14", "D", "task", "AFK", "Verificare contratto SQLite", "Eseguire il contratto repository contro SQLite e verificare che produca gli stessi esiti del fake.", ("D05", "D07", "D09", "D11", "D13")),

        ("E01", "E", "task", "AFK", "Definire package protobuf", "Definire package, namespace e versione iniziale del contratto protobuf.", ("A13", "B03")),
        ("E02", "E", "task", "AFK", "Test schema coordinate", "Scrivere test di contratto per coordinate valide, mancanti e non finite.", ("C01", "E01")),
        ("E03", "E", "task", "AFK", "Definire messaggi punti", "Definire messaggi protobuf per punto e comandi di aggiunta, movimento e rimozione.", ("E02", "C08")),
        ("E04", "E", "task", "AFK", "Test schema figure", "Scrivere test di contratto per figure, facce e riferimenti invalidi.", ("C14", "E01")),
        ("E05", "E", "task", "AFK", "Definire messaggi figure", "Definire messaggi protobuf per figure e facce richiesti dai test di contratto.", ("E04",)),
        ("E06", "E", "task", "AFK", "Test schema colori", "Scrivere test di contratto per colori e override di faccia.", ("C20", "E01")),
        ("E07", "E", "task", "AFK", "Definire messaggi colori", "Definire messaggi protobuf per colori richiesti dai test di contratto.", ("E06",)),
        ("E08", "E", "task", "AFK", "Test schema credenziali", "Scrivere test di contratto per registrazione, login e credenziali mancanti.", ("A10", "E01")),
        ("E09", "E", "task", "AFK", "Definire messaggi credenziali", "Definire messaggi protobuf per registrazione e login richiesti dai test.", ("E08",)),
        ("E10", "E", "task", "AFK", "Definire servizi gRPC", "Definire i quattro servizi Auth, Points, Figures e Geometry, con metodi esclusivamente gRPC e nessun endpoint HTTP REST.", ("E03", "E05", "E07", "E09")),
        ("E11", "E", "task", "AFK", "Test mapping errori gRPC", "Scrivere test per la traduzione degli errori di dominio verso status gRPC e messaggi sicuri.", ("A07", "E10")),
        ("E12", "E", "task", "AFK", "Definire mapping errori gRPC", "Definire la tabella di mapping che fa passare i test degli status gRPC.", ("E11",)),
        ("E13", "E", "task", "AFK", "Test compatibilità protobuf", "Scrivere test che impediscano modifiche incompatibili ai messaggi e servizi del contratto iniziale.", ("E10",)),
        ("E14", "E", "task", "AFK", "Generare artefatti protobuf", "Verificare che gli artefatti generati dal contratto possano essere prodotti dalla build configurata.", ("E10", "E13", "B11")),

        ("F01", "F", "task", "AFK", "Test regole username", "Scrivere test per username vuoto, duplicato e conforme ai requisiti decisi.", ("A10", "B08")),
        ("F02", "F", "task", "AFK", "Implementare validazione username", "Implementare la validazione username coperta dai test.", ("F01",)),
        ("F03", "F", "task", "AFK", "Test password hash", "Scrivere test che password uguali non vengano persistite in chiaro e che la verifica distingua password errata.", ("A10", "D03")),
        ("F04", "F", "task", "AFK", "Implementare password hash", "Implementare hash e verifica password scegliendo esclusivamente la dipendenza autorizzata.", ("F03",)),
        ("F05", "F", "task", "AFK", "Test registrazione gRPC", "Scrivere test end-to-end per registrazione riuscita, username duplicato e payload mancante.", ("E10", "F02", "F04", "B09")),
        ("F06", "F", "task", "AFK", "Implementare registrazione gRPC", "Implementare il percorso di registrazione fino a far passare i test end-to-end.", ("F05",)),
        ("F07", "F", "task", "AFK", "Test login e token", "Scrivere test per login riuscito, password errata e token o sessione non valida.", ("A09", "F04", "E10", "B09")),
        ("F08", "F", "task", "AFK", "Implementare login e token", "Implementare il minimo meccanismo autenticato che soddisfa i test, senza ruoli o refresh non richiesti.", ("F07",)),
        ("F09", "F", "task", "AFK", "Test accesso non autenticato", "Scrivere test gRPC per rifiutare ogni operazione protetta senza identità valida.", ("A15", "F08", "E10")),
        ("F10", "F", "task", "AFK", "Implementare guardia autenticazione", "Implementare la guardia di autenticazione richiesta dai test.", ("F09",)),
        ("F11", "F", "task", "AFK", "Test isolamento ownership", "Scrivere test gRPC in cui un utente non può leggere o modificare figure di un altro utente.", ("A09", "F10", "D14", "E10")),
        ("F12", "F", "task", "AFK", "Implementare guardia ownership", "Implementare il controllo ownership fino a far passare i test di isolamento.", ("F11",)),
        ("F13", "F", "task", "AFK", "Test flusso geometrico gRPC", "Scrivere test end-to-end per figura, punti, colori, volume, area, errori topologici e ID mancanti.", ("C16", "C18", "C20", "E12", "F12", "B09")),
        ("F14", "F", "task", "AFK", "Implementare adapter geometrico gRPC", "Implementare gli adapter gRPC necessari a far passare il flusso geometrico end-to-end.", ("F13",)),

        ("G01", "G", "task", "AFK", "Eseguire suite unitaria", "Eseguire la suite unitaria completa da directory pulita e registrare l'esito.", ("B12", "C20", "D14", "F04")),
        ("G02", "G", "task", "AFK", "Eseguire suite integrazione", "Eseguire la suite gRPC completa contro il server locale e registrare l'esito.", ("F06", "F08", "F10", "F12", "F14")),
        ("G03", "G", "task", "AFK", "Eseguire check statici", "Eseguire warning policy e controlli statici configurati, fermandosi su ogni anomalia.", ("B10", "G01")),
        ("G04", "G", "task", "AFK", "Verificare build macOS", "Eseguire una build pulita su macOS e verificare che non dipenda da stato nascosto locale.", ("B11", "G01", "G02")),
        ("G05", "G", "task", "AFK", "Verificare matrice requisiti", "Verificare che ogni requisito della matrice abbia una prova eseguita o una dichiarazione esplicita di fuori scope.", ("A16", "G01", "G02")),
        ("G06", "G", "task", "AFK", "Verificare esclusione REST", "Ispezionare il contratto e l'eseguibile per verificare che l'interfaccia pubblica sia gRPC e non esponga endpoint REST.", ("E14", "G02")),
        ("G07", "G", "task", "AFK", "Scrivere guida operativa", "Scrivere istruzioni essenziali per build macOS, test, diagnostica e limiti di portabilità futuri.", ("B05", "G03", "G04")),
        ("G08", "G", "task", "AFK", "Cancello finale di sealing", "Confermare che test, build, controlli, matrice requisiti, contratto gRPC e guida operativa siano verificati prima della consegna.", ("G05", "G06", "G07")),
    ]

    for node_id, branch, node_type, mode, title, question, blockers in nodes:
        mutate.add_node(g, id=node_id, branch=branch, type=node_type, mode=mode,
                        title=title, question=question, blockedBy=blockers)

    mutate.note_add(g, "Progetto di produzione: applicare validazione ai confini, errori diagnosticabili e test deterministici.")
    mutate.note_add(g, "TDD: ogni task di implementazione dipende dal relativo test, non il contrario.")
    mutate.note_add(g, "Fuori scope iniziale: REST, streaming, ruoli complessi, cache, plugin geometrici e supporto operativo multi-DB.")
