/*
 * Mapping punto SQLite della porta repository (nodo D05, coppia GREEN di D04).
 *
 * Implementa le 16 firme di geo_store.h su SQLite, con l'amalgamation 3.53.4
 * vendored in third_party/sqlite (A12/A13). Il nodo D05 è il mapping del PUNTO:
 *
 *  - punti: CRUD completo (insert/get/update/delete) su una tabella `points`,
 *    con versione monotona per record (optimistic concurrency, D12/D13),
 *    persistenza reale su file (la riapertura dello store ritrova i dati,
 *    verificato da D04) e mapping degli errori del contratto
 *    (CONFLICT/NOT_FOUND/INVALID_ARG);
 *  - transazioni: BEGIN/COMMIT/ROLLBACK nativi SQLite (D10/D11 li verificheranno
 *    in profondità);
 *  - figure (D07): CRUD completo del record figura (metadati, owner, facce
 *    orientate i cui vertex_ids referenziano punti, colori di figura e di
 *    faccia) su due tabelle `figures` + `faces`, con versione monotona e
 *    optimistic concurrency, persistenza su file e atomicità del record
 *    completo (delete e update rimuovono/riscrivono anche le facce);
 *  - utenti: fuori scope (D14 contratto completo). Le firme esistono per il link
 *    (la porta richiede che ogni backend definisca TUTTE le funzioni) ma
 *    restituiscono GEO_ERR_NOT_FOUND, con la validazione al confine (NULL, campi
 *    vuoti) che il contratto documenta: il confine si comporta da contratto,
 *    l'accesso dati resta ai nodi dedicati.
 *
 * Sicurezza (M5.1, OWASP A03): ogni accesso ai dati passa da prepared statement
 * con sqlite3_bind_*, mai da concatenazione di stringhe. Lo schema è una costante
 * eseguita con sqlite3_exec (nessun input utente, nessun vettore di injection).
 *
 * Mapping degli errori SQLite -> geo_status (A07, A15 M6.2):
 *  - SQLITE_CONSTRAINT sull'insert del punto = id duplicato -> GEO_ERR_CONFLICT;
 *  - nessuna riga toccata da update/delete: punto assente -> GEO_ERR_NOT_FOUND,
 *    punto presente ma versione non corrente -> GEO_ERR_CONFLICT;
 *  - SQLITE_FULL o altro errore SQLite inatteso (I/O, busy) -> GEO_ERR_CAPACITY,
 *    il codice più vicino del catalogo per un fallimento del backend (A15 M6.2);
 *    nessun dettaglio interno esposto al chiamante (X1).
 *
 * Persistenza: journal di default (rollback journal), non WAL. Per i test di
 * D04 basta che i dati sopravvivano alla chiusura/riapertura; WAL (con i file
 * -wal/-shm) è una scelta del server a valle, non del mapping. SQLITE_THREADSAFE=1
 * (serialized) è impostato dal target CMake `sqlite` (A12): la connessione unica
 * del backend è quindi sicura anche se il dominio restasse a thread singolo.
 *
 * Connessione unica: una sola sqlite3* per handle, coerente con la scelta
 * "connessione unica in serialized" che geo_store.h lasciava a D01/D05 (A12).
 * Tutti gli statement sono preparati una volta in geo_store_create e finalizzati
 * in geo_store_destroy: il dominio è a thread singolo (STANDARD-C.md §1), nessun
 * lock necessario.
 */

#include "geo_store.h"

#include "sqlite3.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Handle opaco della porta: la struttura interna sta qui, nel backend. Contiene
 * la connessione SQLite e gli statement preparati (riusati a ogni accesso). */
struct geo_store {
    sqlite3 *db;

    sqlite3_stmt *stmt_user_insert;
    sqlite3_stmt *stmt_user_find_by_username;
    sqlite3_stmt *stmt_user_find_by_id;

    sqlite3_stmt *stmt_point_insert;
    sqlite3_stmt *stmt_point_get;
    sqlite3_stmt *stmt_point_update;
    sqlite3_stmt *stmt_point_delete;
    sqlite3_stmt *stmt_point_exists;

    sqlite3_stmt *stmt_figure_insert;
    sqlite3_stmt *stmt_figure_get;
    sqlite3_stmt *stmt_figure_update;
    sqlite3_stmt *stmt_figure_delete;
    sqlite3_stmt *stmt_figure_exists;

    sqlite3_stmt *stmt_face_insert;
    sqlite3_stmt *stmt_faces_get;
    sqlite3_stmt *stmt_faces_delete;

    sqlite3_stmt *stmt_tx_begin;
    sqlite3_stmt *stmt_tx_commit;
    sqlite3_stmt *stmt_tx_rollback;

    bool tx_active; /* una transazione è attiva: niente nidificazione (porta) */
};

/* ------------------------------------------------------------- SQL schema */

/* Schema del mapping punto e figura (D05+D07) e utenti (D14). points come da
 * D05; figures e faces sono del mapping figura (D07); users è il mapping utenti
 * del contratto completo (D14): id chiave primaria, username UNIQUE (il duplicato
 * è CONFLICT per la porta, A10/F06 lo mappa su ALREADY_EXISTS) e password_hash
 * opaco (la porta non vede mai la password in chiaro, A10).
 *  - figures: id chiave primaria (id opachi assegnati dal server), label, owner,
 *    version monotona da 1 (optimistic concurrency, D12/D13) e il colore di
 *    figura con presenza (A08: has_color 0/1 + canali RGB 0..255);
 *  - faces: figlia di figures, una riga per faccia indicizzata da face_index
 *    (l'ordine delle facce nel record); vertex_count e v1..v4 = i vertex_ids
 *    della faccia, con l'ordine delle colonne che preserva l'orientamento
 *    (A03: l'ordine dei vertici definisce l'orientamento). Le slot oltre
 *    vertex_count valgono 0 (gli id punto non sono mai zero nel dominio, A04).
 *    has_color/color_* = override di faccia (A08, UC-15), prevale sul colore
 *    di figura. La PRIMARY KEY (figure_id, face_index) impedisce facce
 *    duplicate sullo stesso indice.
 * Nessun vincolo referenziale esplicito: la rimozione delle facce è gestita
 * dal mapping (delete atomica del record), non da PRAGMA foreign_keys. */
#define GEO_SQL_SCHEMA \
    "CREATE TABLE IF NOT EXISTS users (" \
    "  id            INTEGER PRIMARY KEY," \
    "  username      TEXT NOT NULL UNIQUE," \
    "  password_hash TEXT NOT NULL" \
    ");" \
    "CREATE TABLE IF NOT EXISTS points (" \
    "  id      INTEGER PRIMARY KEY," \
    "  x       REAL NOT NULL," \
    "  y       REAL NOT NULL," \
    "  z       REAL NOT NULL," \
    "  owner   INTEGER NOT NULL," \
    "  version INTEGER NOT NULL DEFAULT 1" \
    ");" \
    "CREATE TABLE IF NOT EXISTS figures (" \
    "  id        INTEGER PRIMARY KEY," \
    "  label     TEXT NOT NULL," \
    "  owner     INTEGER NOT NULL," \
    "  version   INTEGER NOT NULL DEFAULT 1," \
    "  has_color INTEGER NOT NULL DEFAULT 0," \
    "  color_r   INTEGER NOT NULL DEFAULT 0," \
    "  color_g   INTEGER NOT NULL DEFAULT 0," \
    "  color_b   INTEGER NOT NULL DEFAULT 0" \
    ");" \
    "CREATE TABLE IF NOT EXISTS faces (" \
    "  figure_id    INTEGER NOT NULL," \
    "  face_index   INTEGER NOT NULL," \
    "  vertex_count INTEGER NOT NULL," \
    "  v1           INTEGER NOT NULL," \
    "  v2           INTEGER NOT NULL," \
    "  v3           INTEGER NOT NULL," \
    "  v4           INTEGER NOT NULL," \
    "  has_color    INTEGER NOT NULL DEFAULT 0," \
    "  color_r      INTEGER NOT NULL DEFAULT 0," \
    "  color_g      INTEGER NOT NULL DEFAULT 0," \
    "  color_b      INTEGER NOT NULL DEFAULT 0," \
    "  PRIMARY KEY (figure_id, face_index)" \
    ");"

/* Testo degli statement preparati. Costanti, nessun input utente: il binding è
 * l'unico canale dei dati (M5.1). */
#define GEO_SQL_USER_INSERT \
    "INSERT INTO users (id, username, password_hash) VALUES (?1, ?2, ?3);"
#define GEO_SQL_USER_FIND_BY_USERNAME \
    "SELECT id, username, password_hash FROM users WHERE username = ?1;"
#define GEO_SQL_USER_FIND_BY_ID \
    "SELECT id, username, password_hash FROM users WHERE id = ?1;"
#define GEO_SQL_POINT_INSERT \
    "INSERT INTO points (id, x, y, z, owner, version) VALUES (?1, ?2, ?3, ?4, ?5, 1);"
#define GEO_SQL_POINT_GET \
    "SELECT x, y, z, owner, version FROM points WHERE id = ?1;"
#define GEO_SQL_POINT_UPDATE \
    "UPDATE points SET x = ?2, y = ?3, z = ?4, owner = ?5, version = version + 1 " \
    "WHERE id = ?1 AND version = ?6;"
#define GEO_SQL_POINT_DELETE \
    "DELETE FROM points WHERE id = ?1 AND version = ?2;"
#define GEO_SQL_POINT_EXISTS \
    "SELECT 1 FROM points WHERE id = ?1;"
#define GEO_SQL_TX_BEGIN "BEGIN;"
#define GEO_SQL_TX_COMMIT "COMMIT;"
#define GEO_SQL_TX_ROLLBACK "ROLLBACK;"

/* Figure: insert assegna la versione 1 (default di colonna, come i punti);
 * update la incrementa con WHERE su id AND version (optimistic concurrency);
 * delete ed exists condizionano o guardano la riga per id e versione. Il
 * colore di figura (A08) è una coppia presenza+RGB. */
#define GEO_SQL_FIGURE_INSERT \
    "INSERT INTO figures (id, label, owner, version, has_color, color_r, color_g, color_b) " \
    "VALUES (?1, ?2, ?3, 1, ?4, ?5, ?6, ?7);"
#define GEO_SQL_FIGURE_GET \
    "SELECT label, owner, version, has_color, color_r, color_g, color_b " \
    "FROM figures WHERE id = ?1;"
#define GEO_SQL_FIGURE_UPDATE \
    "UPDATE figures SET label = ?2, owner = ?3, has_color = ?4, color_r = ?5, " \
    "color_g = ?6, color_b = ?7, version = version + 1 WHERE id = ?1 AND version = ?8;"
#define GEO_SQL_FIGURE_DELETE \
    "DELETE FROM figures WHERE id = ?1 AND version = ?2;"
#define GEO_SQL_FIGURE_EXISTS \
    "SELECT 1 FROM figures WHERE id = ?1;"

/* Facce: una riga per faccia. insert scrive l'intera riga; faces_get le legge
 * ordinate per face_index (l'ordine delle facce del record); faces_delete
 * rimuove tutte le facce di una figura (atomicità del record su delete/update). */
#define GEO_SQL_FACE_INSERT \
    "INSERT INTO faces (figure_id, face_index, vertex_count, v1, v2, v3, v4, " \
    "has_color, color_r, color_g, color_b) " \
    "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11);"
#define GEO_SQL_FACES_GET \
    "SELECT face_index, vertex_count, v1, v2, v3, v4, has_color, color_r, color_g, color_b " \
    "FROM faces WHERE figure_id = ?1 ORDER BY face_index;"
#define GEO_SQL_FACES_DELETE \
    "DELETE FROM faces WHERE figure_id = ?1;"

/* ---------------------------------------------------------------- helpers */

/* Campo testuale del record valido: non vuoto e terminato entro max_len byte
 * (invariante della porta per username e password_hash). Stessa regola del fake
 * (D03): legge solo gli indici [0, max_len], mai oltre il buffer. */
static bool text_field_valid(const char *field, size_t max_len)
{
    size_t i;

    if (field[0] == '\0') {
        return false;
    }
    for (i = 0; i <= max_len; ++i) {
        if (field[i] == '\0') {
            return true;
        }
    }
    return false;
}

/* Riempie un geo_store_user dal risultato corrente di uno statement utente
 * (SELECT id, username, password_hash ...). Azzera il record prima di leggere
 * (nessun residuo per il chiamante) e rifiuta username/password_hash oltre i
 * rispettivi cap del record (file corrotto o manomesso -> false, il chiamante
 * mappa CAPACITY). */
static bool user_row_to_record(sqlite3_stmt *stmt, geo_store_user *out)
{
    const unsigned char *username_text;
    const unsigned char *hash_text;
    int username_len;
    int hash_len;

    memset(out, 0, sizeof *out);
    out->id.value = (uint64_t)sqlite3_column_int64(stmt, 0);

    username_text = sqlite3_column_text(stmt, 1);
    username_len = sqlite3_column_bytes(stmt, 1);
    if (username_len < 0 || username_len > GEO_STORE_USERNAME_MAX) {
        return false;
    }
    if (username_text != NULL && username_len > 0) {
        memcpy(out->username, username_text, (size_t)username_len);
    }
    out->username[username_len > 0 ? username_len : 0] = '\0';

    hash_text = sqlite3_column_text(stmt, 2);
    hash_len = sqlite3_column_bytes(stmt, 2);
    if (hash_len < 0 || hash_len > GEO_STORE_USER_HASH_MAX) {
        return false;
    }
    if (hash_text != NULL && hash_len > 0) {
        memcpy(out->password_hash, hash_text, (size_t)hash_len);
    }
    out->password_hash[hash_len > 0 ? hash_len : 0] = '\0';
    return true;
}

/* Prepara uno statement sulla connessione. true se ok; su fallimento lo statement
 * resta NULL (il chiamante propaga l'errore e fa cleanup). */
static bool prepare_statement(sqlite3 *db, sqlite3_stmt **stmt, const char *sql)
{
    return sqlite3_prepare_v2(db, sql, -1, stmt, NULL) == SQLITE_OK;
}

/* Esegue una costante SQL (schema DDL) senza input utente: sicura da injection
 * per costruzione (M5.1). true se ok. */
static bool exec_schema(sqlite3 *db, const char *sql)
{
    char *errmsg = NULL;
    int rc;

    rc = sqlite3_exec(db, sql, NULL, NULL, &errmsg);
    if (errmsg != NULL) {
        sqlite3_free(errmsg);
    }
    return rc == SQLITE_OK;
}

/* Il punto con l'id dato esiste? Distingue NOT_FOUND da CONFLICT quando una
 * mutazione condizionata sulla versione non tocca alcuna riga. Il reset prima
 * del return rilascia la read lock del SELECT: senza, un altro handle sullo
 * stesso file (concorrenza D12) troverebbe la scrittura bloccata (SQLITE_BUSY
 * -> CAPACITY), come per geo_store_point_get. */
static bool point_exists(geo_store *store, geo_point_id id)
{
    int rc;

    sqlite3_reset(store->stmt_point_exists);
    sqlite3_clear_bindings(store->stmt_point_exists);
    sqlite3_bind_int64(store->stmt_point_exists, 1, (sqlite3_int64)id.value);
    rc = sqlite3_step(store->stmt_point_exists);
    sqlite3_reset(store->stmt_point_exists);
    return rc == SQLITE_ROW;
}

/* Errori SQLite inattesi (non CONFLICT/NOT_FOUND riconosciuti) mappano su
 * GEO_ERR_CAPACITY: il codice più vicino del catalogo per un fallimento del
 * backend (A15 M6.2). Il dettaglio non esce dal backend (X1). */
static geo_status backend_error(void)
{
    return GEO_ERR_CAPACITY;
}

/* La figura con l'id dato esiste? Distingue NOT_FOUND da CONFLICT quando una
 * mutazione condizionata sulla versione non tocca alcuna riga. Funziona anche
 * dentro una transazione (la vista della transazione è coerente). Come
 * point_exists, il reset prima del return rilascia la read lock del SELECT
 * (concorrenza D12). */
static bool figure_exists(geo_store *store, geo_figure_id id)
{
    int rc;

    sqlite3_reset(store->stmt_figure_exists);
    sqlite3_clear_bindings(store->stmt_figure_exists);
    sqlite3_bind_int64(store->stmt_figure_exists, 1, (sqlite3_int64)id.value);
    rc = sqlite3_step(store->stmt_figure_exists);
    sqlite3_reset(store->stmt_figure_exists);
    return rc == SQLITE_ROW;
}

/* Record figura valido al confine: label non vuota e terminata entro il buffer
 * (invariante del dominio, geo_figures.h) e conteggi dentro i cap (faccia con
 * più di GEO_FACE_VERTEX_MAX vertici o figura con più di GEO_FACES_PER_FIGURE_MAX
 * facce sarebbe un over-read dell'array del chiamante: il confine lo rifiuta).
 * Restituisce GEO_OK o GEO_ERR_INVALID_ARG. */
static geo_status figure_record_valid(const geo_figure_record *figure)
{
    size_t i;

    if (!text_field_valid(figure->label, GEO_FIGURE_LABEL_MAX)) {
        return GEO_ERR_INVALID_ARG;
    }
    if (figure->face_count > GEO_FACES_PER_FIGURE_MAX) {
        return GEO_ERR_INVALID_ARG;
    }
    for (i = 0; i < figure->face_count; ++i) {
        if (figure->faces[i].vertex_count > GEO_FACE_VERTEX_MAX) {
            return GEO_ERR_INVALID_ARG;
        }
    }
    return GEO_OK;
}

/* Scrive tutte le facce del record nella tabella faces. L'ordine delle facce è
 * l'indice nel record (face_index), l'ordine dei vertex_ids è l'orientamento
 * (A03): le colonne v1..v4 conservano la sequenza. Le slot oltre vertex_count
 * valgono 0 (id punto non zero nel dominio, A04). true se tutte le insert
 * riescono. */
static bool figure_faces_insert(geo_store *store, const geo_figure_record *figure)
{
    size_t i;
    size_t j;
    sqlite3_stmt *stmt = store->stmt_face_insert;

    for (i = 0; i < figure->face_count; ++i) {
        const geo_face *face = &figure->faces[i];

        sqlite3_reset(stmt);
        sqlite3_clear_bindings(stmt);
        sqlite3_bind_int64(stmt, 1, (sqlite3_int64)figure->id.value);
        sqlite3_bind_int64(stmt, 2, (sqlite3_int64)i);
        sqlite3_bind_int64(stmt, 3, (sqlite3_int64)face->vertex_count);
        for (j = 0; j < GEO_FACE_VERTEX_MAX; ++j) {
            sqlite3_int64 v = 0;
            if (j < face->vertex_count) {
                v = (sqlite3_int64)face->vertex_ids[j].value;
            }
            sqlite3_bind_int64(stmt, 4 + (int)j, v);
        }
        sqlite3_bind_int64(stmt, 8, face->has_color ? 1 : 0);
        sqlite3_bind_int64(stmt, 9, (sqlite3_int64)face->color.r);
        sqlite3_bind_int64(stmt, 10, (sqlite3_int64)face->color.g);
        sqlite3_bind_int64(stmt, 11, (sqlite3_int64)face->color.b);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            return false;
        }
    }
    return true;
}

/*
 * Atomicità del record completo (porta, geo_store.h): insert/update/delete
 * della figura raggruppano la riga figures e le righe faces in un'unica unità
 * atomica. Quando una transazione esplicita è già attiva (tx_active), l'outer
 * transaction fornisce l'atomicità e questo helper non apre nulla: un BEGIN
 * annidato fallirebbe con SQLITE_ERROR. Quando non lo è, apre BEGIN e atomic_end
 * lo chiude (COMMIT su successo, ROLLBACK su fallimento o commit fallito).
 */
static geo_status atomic_begin(geo_store *store, bool *opened)
{
    int rc;

    if (store->tx_active) {
        *opened = false;
        return GEO_OK;
    }
    sqlite3_reset(store->stmt_tx_begin);
    rc = sqlite3_step(store->stmt_tx_begin);
    if (rc != SQLITE_DONE) {
        return backend_error();
    }
    *opened = true;
    return GEO_OK;
}

static geo_status atomic_end(geo_store *store, bool opened, geo_status outcome)
{
    int rc;

    if (!opened) {
        /* Transazione esterna: nessun commit/rollback qui, il chiamante gestisce
         * l'esito della sua transazione. Lo stato parziale su errore resta
         * dentro l'outer transaction e si annulla col rollback del chiamante. */
        return outcome;
    }
    if (outcome != GEO_OK) {
        sqlite3_reset(store->stmt_tx_rollback);
        (void)sqlite3_step(store->stmt_tx_rollback);
        return outcome;
    }
    sqlite3_reset(store->stmt_tx_commit);
    rc = sqlite3_step(store->stmt_tx_commit);
    if (rc != SQLITE_DONE) {
        /* Commit fallito (es. SQLITE_FULL, M6.2): la transazione resta aperta,
         * rollback di pulizia per lasciare lo stato invariato (porta). */
        sqlite3_reset(store->stmt_tx_rollback);
        (void)sqlite3_step(store->stmt_tx_rollback);
        return GEO_ERR_CAPACITY;
    }
    return GEO_OK;
}

/* -------------------------------------------------------- ciclo di vita */

geo_store *geo_store_create(const char *path)
{
    geo_store *store;
    const char *db_path;
    int rc;

    store = (geo_store *)calloc(1, sizeof *store);
    if (store == NULL) {
        return NULL;
    }

    /* path NULL o vuoto = database in memoria (porta, geo_store.h); un percorso
     * ":memory:" esplicito è gestito da SQLite allo stesso modo. */
    db_path = (path == NULL || path[0] == '\0') ? ":memory:" : path;
    rc = sqlite3_open(db_path, &store->db);
    if (rc != SQLITE_OK) {
        sqlite3_close(store->db);
        free(store);
        return NULL;
    }

    if (!exec_schema(store->db, GEO_SQL_SCHEMA) ||
        !prepare_statement(store->db, &store->stmt_user_insert, GEO_SQL_USER_INSERT) ||
        !prepare_statement(store->db, &store->stmt_user_find_by_username, GEO_SQL_USER_FIND_BY_USERNAME) ||
        !prepare_statement(store->db, &store->stmt_user_find_by_id, GEO_SQL_USER_FIND_BY_ID) ||
        !prepare_statement(store->db, &store->stmt_point_insert, GEO_SQL_POINT_INSERT) ||
        !prepare_statement(store->db, &store->stmt_point_get, GEO_SQL_POINT_GET) ||
        !prepare_statement(store->db, &store->stmt_point_update, GEO_SQL_POINT_UPDATE) ||
        !prepare_statement(store->db, &store->stmt_point_delete, GEO_SQL_POINT_DELETE) ||
        !prepare_statement(store->db, &store->stmt_point_exists, GEO_SQL_POINT_EXISTS) ||
        !prepare_statement(store->db, &store->stmt_figure_insert, GEO_SQL_FIGURE_INSERT) ||
        !prepare_statement(store->db, &store->stmt_figure_get, GEO_SQL_FIGURE_GET) ||
        !prepare_statement(store->db, &store->stmt_figure_update, GEO_SQL_FIGURE_UPDATE) ||
        !prepare_statement(store->db, &store->stmt_figure_delete, GEO_SQL_FIGURE_DELETE) ||
        !prepare_statement(store->db, &store->stmt_figure_exists, GEO_SQL_FIGURE_EXISTS) ||
        !prepare_statement(store->db, &store->stmt_face_insert, GEO_SQL_FACE_INSERT) ||
        !prepare_statement(store->db, &store->stmt_faces_get, GEO_SQL_FACES_GET) ||
        !prepare_statement(store->db, &store->stmt_faces_delete, GEO_SQL_FACES_DELETE) ||
        !prepare_statement(store->db, &store->stmt_tx_begin, GEO_SQL_TX_BEGIN) ||
        !prepare_statement(store->db, &store->stmt_tx_commit, GEO_SQL_TX_COMMIT) ||
        !prepare_statement(store->db, &store->stmt_tx_rollback, GEO_SQL_TX_ROLLBACK)) {
        geo_store_destroy(store);
        return NULL;
    }

    return store;
}

void geo_store_destroy(geo_store *store)
{
    if (store == NULL) {
        return;
    }
    sqlite3_finalize(store->stmt_user_insert);
    sqlite3_finalize(store->stmt_user_find_by_username);
    sqlite3_finalize(store->stmt_user_find_by_id);
    sqlite3_finalize(store->stmt_point_insert);
    sqlite3_finalize(store->stmt_point_get);
    sqlite3_finalize(store->stmt_point_update);
    sqlite3_finalize(store->stmt_point_delete);
    sqlite3_finalize(store->stmt_point_exists);
    sqlite3_finalize(store->stmt_figure_insert);
    sqlite3_finalize(store->stmt_figure_get);
    sqlite3_finalize(store->stmt_figure_update);
    sqlite3_finalize(store->stmt_figure_delete);
    sqlite3_finalize(store->stmt_figure_exists);
    sqlite3_finalize(store->stmt_face_insert);
    sqlite3_finalize(store->stmt_faces_get);
    sqlite3_finalize(store->stmt_faces_delete);
    sqlite3_finalize(store->stmt_tx_begin);
    sqlite3_finalize(store->stmt_tx_commit);
    sqlite3_finalize(store->stmt_tx_rollback);
    sqlite3_close(store->db);
    free(store);
}

/* -------------------------------------------------------------- utenti */

/* Utenti (nodo D14, contratto completo): il mapping SQLite degli utenti. Prima
 * di D14 le firme erano stub NOT_FOUND (D05/D07: fuori scope, "arriva con D14");
 * il contratto repository completo esige l'accesso dati utente, quindi tabella
 * `users` e statement sono arrivati qui. Semantica del contratto (geo_store.h):
 * insert con username univoco (CONFLICT su duplicato, A10/F06 lo mappa su
 * ALREADY_EXISTS), find per username e per id, NOT_FOUND su assente, INVALID_ARG
 * su input NULL o campi non validi. Nessuna autorizzazione: la porta non verifica
 * chi chiama (A09). Nessuna mutazione oltre l'insert nel MVP (A10). */

geo_status geo_store_user_insert(geo_store *store, const geo_store_user *user,
                                 geo_store_user *out)
{
    int rc;

    if (store == NULL || user == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (!text_field_valid(user->username, GEO_STORE_USERNAME_MAX) ||
        !text_field_valid(user->password_hash, GEO_STORE_USER_HASH_MAX)) {
        return GEO_ERR_INVALID_ARG;
    }

    sqlite3_reset(store->stmt_user_insert);
    sqlite3_clear_bindings(store->stmt_user_insert);
    sqlite3_bind_int64(store->stmt_user_insert, 1, (sqlite3_int64)user->id.value);
    sqlite3_bind_text(store->stmt_user_insert, 2, user->username, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(store->stmt_user_insert, 3, user->password_hash, -1, SQLITE_TRANSIENT);

    rc = sqlite3_step(store->stmt_user_insert);
    if (rc == SQLITE_DONE) {
        *out = *user;
        return GEO_OK;
    }
    if (rc == SQLITE_CONSTRAINT) {
        /* Vincoli della tabella users: username UNIQUE (duplicato -> CONFLICT) o
         * id PRIMARY KEY (impossibile nel MVP: id assegnati dal server). */
        return GEO_ERR_CONFLICT;
    }
    return backend_error();
}

geo_status geo_store_user_find_by_username(geo_store *store, const char *username,
                                           geo_store_user *out)
{
    int rc;

    if (store == NULL || username == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    sqlite3_reset(store->stmt_user_find_by_username);
    sqlite3_clear_bindings(store->stmt_user_find_by_username);
    sqlite3_bind_text(store->stmt_user_find_by_username, 1, username, -1, SQLITE_TRANSIENT);

    rc = sqlite3_step(store->stmt_user_find_by_username);
    if (rc == SQLITE_DONE) {
        return GEO_ERR_NOT_FOUND;
    }
    if (rc != SQLITE_ROW) {
        return backend_error();
    }
    if (!user_row_to_record(store->stmt_user_find_by_username, out)) {
        return backend_error();
    }
    /* Riga consumata (username UNIQUE, una sola riga possibile): reset che
     * rilascia la read lock implicita del SELECT. */
    sqlite3_reset(store->stmt_user_find_by_username);
    return GEO_OK;
}

geo_status geo_store_user_find_by_id(geo_store *store, geo_owner_id id,
                                     geo_store_user *out)
{
    int rc;

    if (store == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    sqlite3_reset(store->stmt_user_find_by_id);
    sqlite3_clear_bindings(store->stmt_user_find_by_id);
    sqlite3_bind_int64(store->stmt_user_find_by_id, 1, (sqlite3_int64)id.value);

    rc = sqlite3_step(store->stmt_user_find_by_id);
    if (rc == SQLITE_DONE) {
        return GEO_ERR_NOT_FOUND;
    }
    if (rc != SQLITE_ROW) {
        return backend_error();
    }
    if (!user_row_to_record(store->stmt_user_find_by_id, out)) {
        return backend_error();
    }
    /* Riga consumata (id PRIMARY KEY, una sola riga possibile): reset che
     * rilascia la read lock implicita del SELECT. */
    sqlite3_reset(store->stmt_user_find_by_id);
    return GEO_OK;
}

/* --------------------------------------------------------------- punti */

geo_status geo_store_point_insert(geo_store *store, const geo_point_record *point,
                                  geo_store_version *out_version)
{
    int rc;

    if (store == NULL || point == NULL || out_version == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    sqlite3_reset(store->stmt_point_insert);
    sqlite3_clear_bindings(store->stmt_point_insert);
    sqlite3_bind_int64(store->stmt_point_insert, 1, (sqlite3_int64)point->id.value);
    sqlite3_bind_double(store->stmt_point_insert, 2, point->coords.x);
    sqlite3_bind_double(store->stmt_point_insert, 3, point->coords.y);
    sqlite3_bind_double(store->stmt_point_insert, 4, point->coords.z);
    sqlite3_bind_int64(store->stmt_point_insert, 5, (sqlite3_int64)point->owner.value);

    rc = sqlite3_step(store->stmt_point_insert);
    if (rc == SQLITE_DONE) {
        *out_version = (geo_store_version)1;
        return GEO_OK;
    }
    if (rc == SQLITE_CONSTRAINT) {
        /* L'unico vincolo della tabella è la chiave primaria su id: l'insert con
         * un id già presente è l'unico CONSTRAINT possibile -> CONFLICT. */
        return GEO_ERR_CONFLICT;
    }
    return backend_error();
}

geo_status geo_store_point_get(geo_store *store, geo_point_id id,
                               geo_point_record *out, geo_store_version *out_version)
{
    int rc;

    if (store == NULL || out == NULL || out_version == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    sqlite3_reset(store->stmt_point_get);
    sqlite3_clear_bindings(store->stmt_point_get);
    sqlite3_bind_int64(store->stmt_point_get, 1, (sqlite3_int64)id.value);

    rc = sqlite3_step(store->stmt_point_get);
    if (rc == SQLITE_ROW) {
        out->id = id;
        out->coords.x = sqlite3_column_double(store->stmt_point_get, 0);
        out->coords.y = sqlite3_column_double(store->stmt_point_get, 1);
        out->coords.z = sqlite3_column_double(store->stmt_point_get, 2);
        out->owner.value = (uint64_t)sqlite3_column_int64(store->stmt_point_get, 3);
        *out_version = (geo_store_version)sqlite3_column_int64(store->stmt_point_get, 4);
        /* Riga consumata (id è PRIMARY KEY, una sola riga possibile): reset che
         * rilascia la read lock implicita del SELECT. Senza, un secondo handle
         * sullo stesso file (concorrenza D12) tiene un lock SHARED che blocca la
         * scrittura del primo (SQLITE_BUSY -> CAPACITY). Stesso pattern di
         * geo_store_figure_get. */
        sqlite3_reset(store->stmt_point_get);
        return GEO_OK;
    }
    if (rc == SQLITE_DONE) {
        return GEO_ERR_NOT_FOUND;
    }
    return backend_error();
}

geo_status geo_store_point_update(geo_store *store, const geo_point_record *point,
                                  geo_store_version expected,
                                  geo_store_version *out_version)
{
    int rc;
    int changed;

    if (store == NULL || point == NULL || out_version == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    sqlite3_reset(store->stmt_point_update);
    sqlite3_clear_bindings(store->stmt_point_update);
    sqlite3_bind_int64(store->stmt_point_update, 1, (sqlite3_int64)point->id.value);
    sqlite3_bind_double(store->stmt_point_update, 2, point->coords.x);
    sqlite3_bind_double(store->stmt_point_update, 3, point->coords.y);
    sqlite3_bind_double(store->stmt_point_update, 4, point->coords.z);
    sqlite3_bind_int64(store->stmt_point_update, 5, (sqlite3_int64)point->owner.value);
    sqlite3_bind_int64(store->stmt_point_update, 6, (sqlite3_int64)expected);

    rc = sqlite3_step(store->stmt_point_update);
    if (rc != SQLITE_DONE) {
        return backend_error();
    }
    changed = sqlite3_changes(store->db);
    if (changed == 0) {
        /* Nessuna riga aggiornata: la WHERE su id AND version non ha trovato
         * nulla. Se il punto esiste, la versione non era quella attesa
         * (CONFLICT); se non esiste, NOT_FOUND. */
        if (point_exists(store, point->id)) {
            return GEO_ERR_CONFLICT;
        }
        return GEO_ERR_NOT_FOUND;
    }
    /* changed == 1: la WHERE ha trovato la riga con version == expected, quindi
     * la nuova versione è deterministicamente expected + 1. Nessuna query extra. */
    *out_version = expected + (geo_store_version)1;
    return GEO_OK;
}

geo_status geo_store_point_delete(geo_store *store, geo_point_id id,
                                  geo_store_version expected)
{
    int rc;
    int changed;

    if (store == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    sqlite3_reset(store->stmt_point_delete);
    sqlite3_clear_bindings(store->stmt_point_delete);
    sqlite3_bind_int64(store->stmt_point_delete, 1, (sqlite3_int64)id.value);
    sqlite3_bind_int64(store->stmt_point_delete, 2, (sqlite3_int64)expected);

    rc = sqlite3_step(store->stmt_point_delete);
    if (rc != SQLITE_DONE) {
        return backend_error();
    }
    changed = sqlite3_changes(store->db);
    if (changed == 0) {
        if (point_exists(store, id)) {
            return GEO_ERR_CONFLICT;
        }
        return GEO_ERR_NOT_FOUND;
    }
    return GEO_OK;
}

/* -------------------------------------------------------------- figure */

/* Mapping figura (nodo D07, coppia GREEN di D06). Stesso stile del mapping
 * punto: prepared statement, versione monotona, optimistic concurrency
 * (D12/D13), mapping errori SQLite -> geo_status. Ogni mutazione è atomica sul
 * record completo: la riga figures e le sue righe faces (atomicità della porta,
 * geo_store.h) viaggiano in un'unica transazione quando non c'è già una
 * transazione esterna (atomic_begin/atomic_end). Le facce conservano l'ordine
 * (face_index) e l'orientamento (l'ordine dei vertex_ids nelle colonne v1..v4);
 * i colori di figura e di faccia (A08) sono persistiti con la presenza
 * has_color. I vertex_ids sono riferimenti opachi a punti (A04): la porta non
 * li valida (la rimozione protetta dei punti referenziati è del dominio, A04). */

geo_status geo_store_figure_insert(geo_store *store, const geo_figure_record *figure,
                                   geo_store_version *out_version)
{
    geo_status st;
    bool opened;
    int rc;

    if (store == NULL || figure == NULL || out_version == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    st = figure_record_valid(figure);
    if (st != GEO_OK) {
        return st;
    }

    st = atomic_begin(store, &opened);
    if (st != GEO_OK) {
        return st;
    }

    sqlite3_reset(store->stmt_figure_insert);
    sqlite3_clear_bindings(store->stmt_figure_insert);
    sqlite3_bind_int64(store->stmt_figure_insert, 1, (sqlite3_int64)figure->id.value);
    sqlite3_bind_text(store->stmt_figure_insert, 2, figure->label, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(store->stmt_figure_insert, 3, (sqlite3_int64)figure->owner.value);
    sqlite3_bind_int64(store->stmt_figure_insert, 4, figure->has_color ? 1 : 0);
    sqlite3_bind_int64(store->stmt_figure_insert, 5, (sqlite3_int64)figure->color.r);
    sqlite3_bind_int64(store->stmt_figure_insert, 6, (sqlite3_int64)figure->color.g);
    sqlite3_bind_int64(store->stmt_figure_insert, 7, (sqlite3_int64)figure->color.b);

    rc = sqlite3_step(store->stmt_figure_insert);
    if (rc == SQLITE_CONSTRAINT) {
        /* Unico vincolo della tabella: chiave primaria su id. Insert con id già
         * presente -> CONFLICT. Il rollback chiude la transazione interna. */
        return atomic_end(store, opened, GEO_ERR_CONFLICT);
    }
    if (rc != SQLITE_DONE) {
        return atomic_end(store, opened, backend_error());
    }

    if (!figure_faces_insert(store, figure)) {
        return atomic_end(store, opened, backend_error());
    }

    st = atomic_end(store, opened, GEO_OK);
    if (st != GEO_OK) {
        return st;
    }
    *out_version = (geo_store_version)1;
    return GEO_OK;
}

geo_status geo_store_figure_get(geo_store *store, geo_figure_id id,
                                geo_figure_record *out, geo_store_version *out_version)
{
    const unsigned char *label_text;
    int label_len;
    int rc;
    int col;
    int face_count = 0;

    if (store == NULL || out == NULL || out_version == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    sqlite3_reset(store->stmt_figure_get);
    sqlite3_clear_bindings(store->stmt_figure_get);
    sqlite3_bind_int64(store->stmt_figure_get, 1, (sqlite3_int64)id.value);

    rc = sqlite3_step(store->stmt_figure_get);
    if (rc == SQLITE_DONE) {
        return GEO_ERR_NOT_FOUND;
    }
    if (rc != SQLITE_ROW) {
        return backend_error();
    }

    /* Record pulito prima di riempirlo: le facce oltre face_count e i colori
     * assenti restano azzerati (nessun residuo per il chiamante). */
    memset(out, 0, sizeof *out);
    out->id = id;

    label_text = sqlite3_column_text(store->stmt_figure_get, 0);
    label_len = sqlite3_column_bytes(store->stmt_figure_get, 0);
    if (label_len > GEO_FIGURE_LABEL_MAX) {
        /* File corrotto o manomesso: label oltre il cap del record. */
        return backend_error();
    }
    if (label_text != NULL && label_len > 0) {
        memcpy(out->label, label_text, (size_t)label_len);
    }
    out->label[label_len > 0 ? label_len : 0] = '\0';

    out->owner.value = (uint64_t)sqlite3_column_int64(store->stmt_figure_get, 1);
    *out_version = (geo_store_version)sqlite3_column_int64(store->stmt_figure_get, 2);
    out->has_color = sqlite3_column_int64(store->stmt_figure_get, 3) != 0;
    out->color.r = (uint8_t)sqlite3_column_int64(store->stmt_figure_get, 4);
    out->color.g = (uint8_t)sqlite3_column_int64(store->stmt_figure_get, 5);
    out->color.b = (uint8_t)sqlite3_column_int64(store->stmt_figure_get, 6);

    /* Rigà consumata (id è PRIMARY KEY, una sola riga possibile): reset che
     * rilascia la read lock implicita del SELECT prima di usare stmt_faces_get
     * sulla stessa connessione (niente statement a metà). */
    sqlite3_reset(store->stmt_figure_get);

    /* Facce in ordine di face_index (l'ordine del record). Guardie sui cap:
     * un file corrotto con più facce di GEO_FACES_PER_FIGURE_MAX o una faccia
     * con più vertici di GEO_FACE_VERTEX_MAX farebbe overflow del record. */
    sqlite3_reset(store->stmt_faces_get);
    sqlite3_clear_bindings(store->stmt_faces_get);
    sqlite3_bind_int64(store->stmt_faces_get, 1, (sqlite3_int64)id.value);
    for (;;) {
        geo_face *face;
        sqlite3_int64 vertex_count;

        rc = sqlite3_step(store->stmt_faces_get);
        if (rc == SQLITE_DONE) {
            break;
        }
        if (rc != SQLITE_ROW) {
            return backend_error();
        }
        if (face_count >= GEO_FACES_PER_FIGURE_MAX) {
            return backend_error();
        }

        face = &out->faces[face_count];
        vertex_count = sqlite3_column_int64(store->stmt_faces_get, 1);
        if (vertex_count < 0 || vertex_count > GEO_FACE_VERTEX_MAX) {
            return backend_error();
        }
        face->vertex_count = (size_t)vertex_count;
        for (col = 0; col < GEO_FACE_VERTEX_MAX; ++col) {
            face->vertex_ids[col].value =
                (uint64_t)sqlite3_column_int64(store->stmt_faces_get, 2 + col);
        }
        face->has_color = sqlite3_column_int64(store->stmt_faces_get, 6) != 0;
        face->color.r = (uint8_t)sqlite3_column_int64(store->stmt_faces_get, 7);
        face->color.g = (uint8_t)sqlite3_column_int64(store->stmt_faces_get, 8);
        face->color.b = (uint8_t)sqlite3_column_int64(store->stmt_faces_get, 9);
        ++face_count;
    }
    out->face_count = (size_t)face_count;

    return GEO_OK;
}

geo_status geo_store_figure_update(geo_store *store, const geo_figure_record *figure,
                                   geo_store_version expected,
                                   geo_store_version *out_version)
{
    geo_status st;
    bool opened;
    int rc;
    int changed;

    if (store == NULL || figure == NULL || out_version == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    st = figure_record_valid(figure);
    if (st != GEO_OK) {
        return st;
    }

    st = atomic_begin(store, &opened);
    if (st != GEO_OK) {
        return st;
    }

    sqlite3_reset(store->stmt_figure_update);
    sqlite3_clear_bindings(store->stmt_figure_update);
    sqlite3_bind_int64(store->stmt_figure_update, 1, (sqlite3_int64)figure->id.value);
    sqlite3_bind_text(store->stmt_figure_update, 2, figure->label, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(store->stmt_figure_update, 3, (sqlite3_int64)figure->owner.value);
    sqlite3_bind_int64(store->stmt_figure_update, 4, figure->has_color ? 1 : 0);
    sqlite3_bind_int64(store->stmt_figure_update, 5, (sqlite3_int64)figure->color.r);
    sqlite3_bind_int64(store->stmt_figure_update, 6, (sqlite3_int64)figure->color.g);
    sqlite3_bind_int64(store->stmt_figure_update, 7, (sqlite3_int64)figure->color.b);
    sqlite3_bind_int64(store->stmt_figure_update, 8, (sqlite3_int64)expected);

    rc = sqlite3_step(store->stmt_figure_update);
    if (rc != SQLITE_DONE) {
        return atomic_end(store, opened, backend_error());
    }
    changed = sqlite3_changes(store->db);
    if (changed == 0) {
        /* WHERE su id AND version non ha toccato nulla: se la figura esiste la
         * versione era stantia (CONFLICT), altrimenti è assente (NOT_FOUND). */
        if (figure_exists(store, figure->id)) {
            return atomic_end(store, opened, GEO_ERR_CONFLICT);
        }
        return atomic_end(store, opened, GEO_ERR_NOT_FOUND);
    }

    /* Le facce si sostituiscono in blocco: via le vecchie, dentro le nuove,
     * nella stessa transazione (atomicità del record su update). */
    sqlite3_reset(store->stmt_faces_delete);
    sqlite3_clear_bindings(store->stmt_faces_delete);
    sqlite3_bind_int64(store->stmt_faces_delete, 1, (sqlite3_int64)figure->id.value);
    rc = sqlite3_step(store->stmt_faces_delete);
    if (rc != SQLITE_DONE) {
        return atomic_end(store, opened, backend_error());
    }

    if (!figure_faces_insert(store, figure)) {
        return atomic_end(store, opened, backend_error());
    }

    st = atomic_end(store, opened, GEO_OK);
    if (st != GEO_OK) {
        return st;
    }
    /* changed == 1: la WHERE ha trovato la riga con version == expected, quindi
     * la nuova versione è deterministicamente expected + 1. */
    *out_version = expected + (geo_store_version)1;
    return GEO_OK;
}

geo_status geo_store_figure_delete(geo_store *store, geo_figure_id id,
                                   geo_store_version expected)
{
    geo_status st;
    bool opened;
    int rc;
    int changed;

    if (store == NULL) {
        return GEO_ERR_INVALID_ARG;
    }

    st = atomic_begin(store, &opened);
    if (st != GEO_OK) {
        return st;
    }

    /* Figura prima, facce dopo: la WHERE su id AND version discrimina NOT_FOUND
     * da CONFLICT e, in caso di versione stantia, il rollback ripristina le
     * facce già rimosse (atomicità del record su delete). */
    sqlite3_reset(store->stmt_figure_delete);
    sqlite3_clear_bindings(store->stmt_figure_delete);
    sqlite3_bind_int64(store->stmt_figure_delete, 1, (sqlite3_int64)id.value);
    sqlite3_bind_int64(store->stmt_figure_delete, 2, (sqlite3_int64)expected);

    rc = sqlite3_step(store->stmt_figure_delete);
    if (rc != SQLITE_DONE) {
        return atomic_end(store, opened, backend_error());
    }
    changed = sqlite3_changes(store->db);
    if (changed == 0) {
        if (figure_exists(store, id)) {
            return atomic_end(store, opened, GEO_ERR_CONFLICT);
        }
        return atomic_end(store, opened, GEO_ERR_NOT_FOUND);
    }

    sqlite3_reset(store->stmt_faces_delete);
    sqlite3_clear_bindings(store->stmt_faces_delete);
    sqlite3_bind_int64(store->stmt_faces_delete, 1, (sqlite3_int64)id.value);
    rc = sqlite3_step(store->stmt_faces_delete);
    if (rc != SQLITE_DONE) {
        return atomic_end(store, opened, backend_error());
    }

    return atomic_end(store, opened, GEO_OK);
}

/* --------------------------------------------------------- transazioni */

/* Transazioni SQLite native (D10/D11 le verificheranno in profondità). Il flag
 * tx_active replica il divieto di nidificazione e gli errori senza transazione
 * attiva che la porta documenta. Ogni singola mutazione è già atomica fuori da
 * una transazione (autocommit SQLite): qui il gruppo diventa un'unità atomica. */

geo_status geo_store_tx_begin(geo_store *store)
{
    int rc;

    if (store == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (store->tx_active) {
        return GEO_ERR_INVALID_ARG; /* niente nidificazione nel MVP */
    }
    sqlite3_reset(store->stmt_tx_begin);
    rc = sqlite3_step(store->stmt_tx_begin);
    if (rc != SQLITE_DONE) {
        return backend_error();
    }
    store->tx_active = true;
    return GEO_OK;
}

geo_status geo_store_tx_commit(geo_store *store)
{
    int rc;

    if (store == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (!store->tx_active) {
        return GEO_ERR_INVALID_ARG;
    }
    sqlite3_reset(store->stmt_tx_commit);
    rc = sqlite3_step(store->stmt_tx_commit);
    if (rc != SQLITE_DONE) {
        /* Commit fallito (es. SQLITE_FULL, M6.2): la transazione resta attiva e
         * lo stato persistito è invariato (porta); il chiamante deve fare
         * rollback. D10/D11 verificheranno questo percorso. */
        return GEO_ERR_CAPACITY;
    }
    store->tx_active = false;
    return GEO_OK;
}

geo_status geo_store_tx_rollback(geo_store *store)
{
    int rc;

    if (store == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (!store->tx_active) {
        return GEO_ERR_INVALID_ARG;
    }
    sqlite3_reset(store->stmt_tx_rollback);
    rc = sqlite3_step(store->stmt_tx_rollback);
    if (rc != SQLITE_DONE) {
        return backend_error();
    }
    store->tx_active = false;
    return GEO_OK;
}
