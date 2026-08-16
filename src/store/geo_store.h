#ifndef GEO_STORE_H
#define GEO_STORE_H

/*
 * Porta repository del ramo D (nodo D01).
 *
 * Definisce l'interfaccia minima per salvare e caricare le risorse del MVP:
 * utenti, punti e figure. È una porta, non un'implementazione: i tipi e le
 * firme sono C puro e indipendenti da SQLite (A13); il backend concreto è
 * scelto al link (polimorfismo a link-time) fra il fake in memoria (D03) e il
 * mapping SQLite (D05+), come prescrive A14 ("la stessa suite compilata contro
 * il mapping SQLite"). Ogni backend implementa TUTTE le funzioni dichiarate
 * qui, incluso il costruttore comune geo_store_create: un consumatore non può
 * linkare due backend insieme (simboli duplicati), quindi la scelta è sempre
 * esplicita.
 *
 * Principi che la porta rispetta:
 *
 *  - Accesso dati, non autorizzazione (A09): i record espongono e persistono
 *    l'owner_id, ma la porta non decide mai se il chiamante ha diritto sulla
 *    risorsa. La decisione sta nel servizio di dominio (F12); la porta si
 *    limita a salvare, caricare e cancellare per id.
 *  - Atomicità: ogni operazione mutante (insert, update, delete) è atomica;
 *    su fallimento lo stato persistito è invariato, nessuna scrittura parziale.
 *    Le transazioni esplicite (geo_store_tx_*) raggruppano più mutazioni in
 *    un'unica unità atomica (D10/D11).
 *  - Conflitto di modifica (UC-18, D12/D13): ogni record persistito porta una
 *    versione monotona. Le mutazioni prendono la versione letta dal chiamante
 *    e falliscono con GEO_ERR_CONFLICT se nel frattempo il record è cambiato
 *    (optimistic concurrency). La porta impone il meccanismo, la strategia
 *    d'uso resta ai servizi.
 *  - Record coerenti coi tipi di dominio: la porta maneggia geo_point_record e
 *    geo_figure_record del dominio (id, coordinate, owner, facce) e il record
 *    utente definito qui; non introduce una duplicazione del modello.
 *  - Niente allocazione nel contratto: i record hanno buffer a dimensione fissa
 *    (pattern del dominio, STANDARD-C.md §5). Il fake e SQLite possono
 *    allocare internamente ciò che serve, ma l'API non richiede al chiamante
 *    nessuna gestione della memoria oltre destroy.
 *
 * Convenzioni (STANDARD-C.md §4): geo_status per lo stato, parametri di uscita
 * per i dati, validazione al confine (NULL, lunghezze). Lo stato dei parametri
 * di uscita su errore non è specificato.
 */

#include "geo_common.h"  /* geo_status (A07), geo_owner_id (A09) */
#include "geo_points.h"  /* geo_point_id, geo_point_record */
#include "geo_figures.h" /* geo_figure_id, geo_figure_record */

#include <stdint.h>

/* Handle opaco della porta: l'implementazione (backend) sta dentro il .c del
 * backend. Il chiamante non ne vede mai la struttura. */
typedef struct geo_store geo_store;

/*
 * Lunghezza massima dello username (A10: 3..32 caratteri), terminatore escluso.
 * Il record riserva GEO_STORE_USERNAME_MAX + 1 byte. La convalida del formato
 * (charset [a-z0-9_.-], lunghezza minima) è del layer auth (F01/F02); la porta
 * richiede solo che lo username stia nel buffer e non sia vuoto (invariante di
 * accesso dati).
 */
#define GEO_STORE_USERNAME_MAX 32

/*
 * Dimensione massima della stringa PHC del password hash (A10: forma
 * pbkdf2-sha256$<iterazioni>$<salt_b64>$<hash_b64>). È un campo opaco per la
 * porta: il repository non vede mai la password in chiaro, riceve solo questa
 * stringa già hashata dal layer auth (F03/F04). 256 byte coprono il formato PHC
 * con iterazioni a 6 cifre e hash SHA-256, con margine.
 */
#define GEO_STORE_USER_HASH_MAX 256

/*
 * Versione di un record persistito (optimistic concurrency, D12/D13).
 * Monotona per record: parte da 1 all'insert e cresce a ogni update. Il
 * chiamante la legge con la get e la ripassa alle mutazioni; uno scarto fra
 * la versione attesa e quella corrente produce GEO_ERR_CONFLICT.
 */
typedef uint64_t geo_store_version;

/*
 * Record utente persistito (A10, D01/D03). {id, username, password_hash}:
 * id è geo_owner_id, il principal canonico su cui si chiava l'ownership (A09);
 * username è l'identificatore di login, univoco; password_hash è la stringa PHC
 * opaca, mai la password in chiaro. Nessun percorso di update/delete utente nel
 * MVP (A10): gli utenti si creano una volta e si leggono.
 */
typedef struct geo_store_user {
    geo_owner_id id;
    char username[GEO_STORE_USERNAME_MAX + 1];
    char password_hash[GEO_STORE_USER_HASH_MAX + 1];
} geo_store_user;

/*
 * Apre un backend della porta e restituisce l'handle, oppure NULL se
 * l'inizializzazione fallisce. path:
 *  - fake (D03): ignorato, il fake è sempre in memoria;
 *  - SQLite (D05+): NULL o ":memory:" per un database in memoria (usato dai
 *    test, A14), altrimenti un percorso di file.
 * La firma comune serve al contratto D02/D14: la stessa suite chiama
 * geo_store_create(NULL) e il backend si risolve al link. Il chiamante rilascia
 * l'handle con geo_store_destroy. La scelta della connessione unica per il
 * backend SQLite è coerente col dominio a thread singolo (STANDARD-C.md §1,
 * A13 lasciava la scelta a D01/D05).
 */
geo_store *geo_store_create(const char *path);

/* Chiude il backend e rilascia ogni risorsa. store non deve essere NULL. */
void geo_store_destroy(geo_store *store);

/*
 * ------------------------------------------------------------------ Utenti
 * (A10; consumati da F03/F05/F07 via fake D03 e SQLite D14)
 */

/*
 * Inserisce un nuovo utente. user e out non devono essere NULL; username e
 * password_hash devono essere non vuoti e stare nei rispettivi buffer
 * (GEO_ERR_INVALID_ARG). Lo username deve essere univoco: se esiste già un
 * utente con lo stesso username, GEO_ERR_CONFLICT (il layer auth lo mappa su
 * ALREADY_EXISTS, A10/F06; il catalogo A07 non ha un codice dedicato). Su
 * successo copia il record persistito in out. Nessuna autorizzazione: la porta
 * non verifica chi chiama.
 */
geo_status geo_store_user_insert(geo_store *store, const geo_store_user *user,
                                 geo_store_user *out);

/* Cerca l'utente per username (login, F07). username non deve essere NULL.
 * GEO_ERR_NOT_FOUND se assente; su successo copia il record in out. */
geo_status geo_store_user_find_by_username(geo_store *store, const char *username,
                                           geo_store_user *out);

/* Cerca l'utente per id (risoluzione del principal, F10). out non deve essere
 * NULL. GEO_ERR_NOT_FOUND se assente; su successo copia il record in out. */
geo_status geo_store_user_find_by_id(geo_store *store, geo_owner_id id,
                                     geo_store_user *out);

/*
 * --------------------------------------------------------------- Punti
 * (A04, A09; consumati da D04/D05 e, alla ri-aggancio dei servizi, da geo_points)
 */

/* Inserisce un nuovo punto. store e out_version non devono essere NULL.
 * Se esiste già un punto con lo stesso id, GEO_ERR_CONFLICT (id assegnati dal
 * server, non dovrebbe accadere); superata la capacità del backend,
 * GEO_ERR_CAPACITY (A07). Su successo assegna al record la versione 1 e la
 * copia in out_version. Non verifica riferimenti: la rimozione protetta dei
 * punti referenziati è del servizio di dominio (A04, C07/C08), non della porta. */
geo_status geo_store_point_insert(geo_store *store, const geo_point_record *point,
                                  geo_store_version *out_version);

/* Aggiorna un punto esistente in place (UC-04: coordinate, id e owner
 * preservati). expected è la versione letta con la get: se il record non
 * esiste GEO_ERR_NOT_FOUND; se la versione corrente differisce da expected,
 * GEO_ERR_CONFLICT (modifica concorrente o obsoleta, D12/D13). Su successo
 * incrementa la versione e la copia in out_version. store e out_version non
 * devono essere NULL. */
geo_status geo_store_point_update(geo_store *store, const geo_point_record *point,
                                  geo_store_version expected,
                                  geo_store_version *out_version);

/* Legge un punto per id. store, out e out_version non devono essere NULL.
 * GEO_ERR_NOT_FOUND se assente; su successo copia il record e la sua versione
 * corrente. È il presupposto delle mutazioni successive. */
geo_status geo_store_point_get(geo_store *store, geo_point_id id,
                               geo_point_record *out, geo_store_version *out_version);

/* Cancella un punto per id. expected è la versione letta: GEO_ERR_NOT_FOUND se
 * assente, GEO_ERR_CONFLICT se la versione non torna. Su successo il record è
 * rimosso atomicamente. Non verifica riferimenti da facce (responsabilità del
 * servizio di dominio, A04): un backend che imponga vincoli referenziali può
 * rifiutare con un geo_status di dominio documentato dal backend stesso. */
geo_status geo_store_point_delete(geo_store *store, geo_point_id id,
                                  geo_store_version expected);

/*
 * -------------------------------------------------------------- Figure
 * (A03, A09; consumati da D06/D07 e, alla ri-aggancio dei servizi, da geo_figures)
 */

/* Inserisce una nuova figura (record completo: id, label, owner, facce; i
 * colori di C20, quando arriveranno, sono campi dello stesso record). stesse
 * regole di point_insert: id duplicato GEO_ERR_CONFLICT, capacità esaurita
 * GEO_ERR_CAPACITY, su successo versione 1 in out_version. store e out_version
 * non devono essere NULL. */
geo_status geo_store_figure_insert(geo_store *store, const geo_figure_record *figure,
                                   geo_store_version *out_version);

/* Aggiorna una figura esistente (es. aggiunta faccia, C12; colori, C20).
 * expected è la versione letta: GEO_ERR_NOT_FOUND se assente, GEO_ERR_CONFLICT
 * se la versione non torna. Su successo incrementa la versione in out_version.
 * store e out_version non devono essere NULL. */
geo_status geo_store_figure_update(geo_store *store, const geo_figure_record *figure,
                                   geo_store_version expected,
                                   geo_store_version *out_version);

/* Legge una figura per id (inclusi facce e, a regime, colori). store, out e
 * out_version non devono essere NULL. GEO_ERR_NOT_FOUND se assente. */
geo_status geo_store_figure_get(geo_store *store, geo_figure_id id,
                                geo_figure_record *out, geo_store_version *out_version);

/* Cancella una figura per id. expected è la versione letta: GEO_ERR_NOT_FOUND
 * se assente, GEO_ERR_CONFLICT se la versione non torna. Su successo il record
 * è rimosso atomicamente. */
geo_status geo_store_figure_delete(geo_store *store, geo_figure_id id,
                                   geo_store_version expected);

/*
 * --------------------------------------------------------- Transazioni
 * (D10/D11: una scrittura parziale o fallita non lascia una risorsa a metà)
 */

/* Inizia una transazione: da qui fino a commit/rollback ogni mutazione della
 * stessa porta appartiene a un'unica unità atomica. GEO_ERR_INVALID_ARG se è
 * già attiva una transazione (niente nidificazione nel MVP). Fuori da una
 * transazione ogni singola mutazione è già atomica per contratto. */
geo_status geo_store_tx_begin(geo_store *store);

/* Rende persistente la transazione corrente. GEO_ERR_INVALID_ARG se nessuna
 * transazione è attiva; GEO_ERR_CAPACITY se il backend non riesce a
 * committare (es. spazio esaurito): in tal caso la transazione resta attiva e
 * lo stato persistito è invariato, il chiamante deve chiamare geo_store_tx_rollback. */
geo_status geo_store_tx_commit(geo_store *store);

/* Annulla la transazione corrente: nessuna mutazione del gruppo viene
 * persistita. GEO_ERR_INVALID_ARG se nessuna transazione è attiva. */
geo_status geo_store_tx_rollback(geo_store *store);

#endif /* GEO_STORE_H */
