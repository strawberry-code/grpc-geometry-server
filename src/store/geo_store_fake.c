/*
 * Fake in memoria della porta repository (nodo D03, coppia GREEN di D02).
 *
 * Implementa tutte le 16 firme di geo_store.h con uno stato completamente in
 * memoria, senza dipendenze esterne. È il backend dei test veloci del contratto
 * repository: la stessa suite contract_store (D02) verrà ricompilata identica
 * contro il mapping SQLite (D14) per A14, quindi qui valgono solo le firme della
 * porta e geo_store_create(NULL), mai dettagli del backend.
 *
 * Semantica del contratto (geo_store.h):
 *  - utenti: insert con username univoco (CONFLICT su duplicato), find per
 *    username e per id, NOT_FOUND su assente, INVALID_ARG su input NULL o
 *    username/password_hash non validi;
 *  - punti e figure: insert (versione 1), get, update e delete con optimistic
 *    concurrency (D12/D13): la versione letta con la get va ripassata alla
 *    mutazione, uno scarto produce CONFLICT, una risorsa assente NOT_FOUND,
 *    superata la capacità GEO_ERR_CAPACITY;
 *  - transazioni: shadow-paging. begin fotografa lo stato corrente, le
 *    mutazioni del gruppo operano sullo stato vivo, commit le rende permanenti
 *    e rollback ripristina la fotografia. Niente nidificazione (INVALID_ARG) e
 *    INVALID_ARG su commit/rollback senza begin attivo.
 *
 * Scelte deliberate:
 *  - per punti e figure le capacità riusano i cap del dominio (GEO_POINTS_MAX,
 *    GEO_FIGURES_MAX); per gli utenti il dominio non definisce un cap (A10),
 *    quindi il fake ne introduce uno locale (GEO_STORE_USER_CAP).
 *  - lo stato è un unico struct con un membro "live" e la copia "snapshot"
 *    usata dalle transazioni. Il costo (qualche MB per store al cap del dominio)
 *    è accettabile per un fake di test: la semplicità del shadow-paging vale il
 *    prezzo e mantiene il codice lineare da verificare.
 *  - l'API non alloca (buffer fissi in geo_store.h): il fake alloca solo
 *    l'handle in geo_store_create e lo rilascia in geo_store_destroy.
 */

#include "geo_store.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* Capacità del fake. Punti e figure: cap del dominio (geo_points.h, geo_figures.h).
 * Utenti: il dominio non ne definisce uno (A10), quindi il cap è locale. */
#define GEO_STORE_USER_CAP 256
#define GEO_STORE_POINT_CAP GEO_POINTS_MAX
#define GEO_STORE_FIGURE_CAP GEO_FIGURES_MAX

typedef struct geo_store_state {
    geo_store_user users[GEO_STORE_USER_CAP];
    size_t user_count;

    geo_point_record points[GEO_STORE_POINT_CAP];
    geo_store_version point_versions[GEO_STORE_POINT_CAP];
    size_t point_count;

    geo_figure_record figures[GEO_STORE_FIGURE_CAP];
    geo_store_version figure_versions[GEO_STORE_FIGURE_CAP];
    size_t figure_count;
} geo_store_state;

struct geo_store {
    geo_store_state live;
    geo_store_state snapshot; /* fotografia di begin, ripristinata da rollback */
    bool tx_active;
};

/* ---------------------------------------------------------------- helper */

/* Campo testuale valido: non vuoto e terminato entro il buffer di max_len+1
 * byte. Invariante documentato in geo_store.h per username e password_hash.
 * Legge solo gli indici [0, max_len], quindi mai oltre il buffer. */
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

static geo_store_user *find_user_by_username(geo_store_state *state, const char *username)
{
    size_t i;

    for (i = 0; i < state->user_count; ++i) {
        if (strcmp(state->users[i].username, username) == 0) {
            return &state->users[i];
        }
    }
    return NULL;
}

static geo_store_user *find_user_by_id(geo_store_state *state, geo_owner_id id)
{
    size_t i;

    for (i = 0; i < state->user_count; ++i) {
        if (state->users[i].id.value == id.value) {
            return &state->users[i];
        }
    }
    return NULL;
}

static geo_point_record *find_point(geo_store_state *state, geo_point_id id,
                                    geo_store_version *version)
{
    size_t i;

    for (i = 0; i < state->point_count; ++i) {
        if (state->points[i].id.value == id.value) {
            if (version != NULL) {
                *version = state->point_versions[i];
            }
            return &state->points[i];
        }
    }
    return NULL;
}

static geo_figure_record *find_figure(geo_store_state *state, geo_figure_id id,
                                      geo_store_version *version)
{
    size_t i;

    for (i = 0; i < state->figure_count; ++i) {
        if (state->figures[i].id.value == id.value) {
            if (version != NULL) {
                *version = state->figure_versions[i];
            }
            return &state->figures[i];
        }
    }
    return NULL;
}

/* -------------------------------------------------------- ciclo di vita */

geo_store *geo_store_create(const char *path)
{
    (void)path;
    return (geo_store *)calloc(1, sizeof(struct geo_store));
}

void geo_store_destroy(geo_store *store)
{
    free(store);
}

/* -------------------------------------------------------------- utenti */

geo_status geo_store_user_insert(geo_store *store, const geo_store_user *user,
                                 geo_store_user *out)
{
    if (store == NULL || user == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (!text_field_valid(user->username, GEO_STORE_USERNAME_MAX) ||
        !text_field_valid(user->password_hash, GEO_STORE_USER_HASH_MAX)) {
        return GEO_ERR_INVALID_ARG;
    }
    if (store->live.user_count >= (size_t)GEO_STORE_USER_CAP) {
        return GEO_ERR_CAPACITY;
    }
    if (find_user_by_username(&store->live, user->username) != NULL) {
        return GEO_ERR_CONFLICT;
    }
    store->live.users[store->live.user_count] = *user;
    ++store->live.user_count;
    *out = *user;
    return GEO_OK;
}

geo_status geo_store_user_find_by_username(geo_store *store, const char *username,
                                           geo_store_user *out)
{
    geo_store_user *found;

    if (store == NULL || username == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    found = find_user_by_username(&store->live, username);
    if (found == NULL) {
        return GEO_ERR_NOT_FOUND;
    }
    *out = *found;
    return GEO_OK;
}

geo_status geo_store_user_find_by_id(geo_store *store, geo_owner_id id,
                                     geo_store_user *out)
{
    geo_store_user *found;

    if (store == NULL || out == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    found = find_user_by_id(&store->live, id);
    if (found == NULL) {
        return GEO_ERR_NOT_FOUND;
    }
    *out = *found;
    return GEO_OK;
}

/* --------------------------------------------------------------- punti */

geo_status geo_store_point_insert(geo_store *store, const geo_point_record *point,
                                  geo_store_version *out_version)
{
    if (store == NULL || point == NULL || out_version == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (store->live.point_count >= (size_t)GEO_STORE_POINT_CAP) {
        return GEO_ERR_CAPACITY;
    }
    if (find_point(&store->live, point->id, NULL) != NULL) {
        return GEO_ERR_CONFLICT;
    }
    store->live.points[store->live.point_count] = *point;
    store->live.point_versions[store->live.point_count] = (geo_store_version)1;
    ++store->live.point_count;
    *out_version = (geo_store_version)1;
    return GEO_OK;
}

geo_status geo_store_point_update(geo_store *store, const geo_point_record *point,
                                  geo_store_version expected,
                                  geo_store_version *out_version)
{
    geo_store_version version;
    geo_point_record *current;

    if (store == NULL || point == NULL || out_version == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    current = find_point(&store->live, point->id, &version);
    if (current == NULL) {
        return GEO_ERR_NOT_FOUND;
    }
    if (version != expected) {
        return GEO_ERR_CONFLICT;
    }
    *current = *point;
    ++version;
    store->live.point_versions[(size_t)(current - store->live.points)] = version;
    *out_version = version;
    return GEO_OK;
}

geo_status geo_store_point_get(geo_store *store, geo_point_id id,
                               geo_point_record *out, geo_store_version *out_version)
{
    geo_store_version version;
    geo_point_record *found;

    if (store == NULL || out == NULL || out_version == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    found = find_point(&store->live, id, &version);
    if (found == NULL) {
        return GEO_ERR_NOT_FOUND;
    }
    *out = *found;
    *out_version = version;
    return GEO_OK;
}

geo_status geo_store_point_delete(geo_store *store, geo_point_id id,
                                  geo_store_version expected)
{
    geo_store_version version;
    geo_point_record *current;
    size_t index;
    size_t i;

    if (store == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    current = find_point(&store->live, id, &version);
    if (current == NULL) {
        return GEO_ERR_NOT_FOUND;
    }
    if (version != expected) {
        return GEO_ERR_CONFLICT;
    }
    index = (size_t)(current - store->live.points);
    for (i = index; i + 1 < store->live.point_count; ++i) {
        store->live.points[i] = store->live.points[i + 1];
        store->live.point_versions[i] = store->live.point_versions[i + 1];
    }
    --store->live.point_count;
    return GEO_OK;
}

/* -------------------------------------------------------------- figure */

geo_status geo_store_figure_insert(geo_store *store, const geo_figure_record *figure,
                                   geo_store_version *out_version)
{
    if (store == NULL || figure == NULL || out_version == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (store->live.figure_count >= (size_t)GEO_STORE_FIGURE_CAP) {
        return GEO_ERR_CAPACITY;
    }
    if (find_figure(&store->live, figure->id, NULL) != NULL) {
        return GEO_ERR_CONFLICT;
    }
    store->live.figures[store->live.figure_count] = *figure;
    store->live.figure_versions[store->live.figure_count] = (geo_store_version)1;
    ++store->live.figure_count;
    *out_version = (geo_store_version)1;
    return GEO_OK;
}

geo_status geo_store_figure_update(geo_store *store, const geo_figure_record *figure,
                                   geo_store_version expected,
                                   geo_store_version *out_version)
{
    geo_store_version version;
    geo_figure_record *current;

    if (store == NULL || figure == NULL || out_version == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    current = find_figure(&store->live, figure->id, &version);
    if (current == NULL) {
        return GEO_ERR_NOT_FOUND;
    }
    if (version != expected) {
        return GEO_ERR_CONFLICT;
    }
    *current = *figure;
    ++version;
    store->live.figure_versions[(size_t)(current - store->live.figures)] = version;
    *out_version = version;
    return GEO_OK;
}

geo_status geo_store_figure_get(geo_store *store, geo_figure_id id,
                                geo_figure_record *out, geo_store_version *out_version)
{
    geo_store_version version;
    geo_figure_record *found;

    if (store == NULL || out == NULL || out_version == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    found = find_figure(&store->live, id, &version);
    if (found == NULL) {
        return GEO_ERR_NOT_FOUND;
    }
    *out = *found;
    *out_version = version;
    return GEO_OK;
}

geo_status geo_store_figure_delete(geo_store *store, geo_figure_id id,
                                   geo_store_version expected)
{
    geo_store_version version;
    geo_figure_record *current;
    size_t index;
    size_t i;

    if (store == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    current = find_figure(&store->live, id, &version);
    if (current == NULL) {
        return GEO_ERR_NOT_FOUND;
    }
    if (version != expected) {
        return GEO_ERR_CONFLICT;
    }
    index = (size_t)(current - store->live.figures);
    for (i = index; i + 1 < store->live.figure_count; ++i) {
        store->live.figures[i] = store->live.figures[i + 1];
        store->live.figure_versions[i] = store->live.figure_versions[i + 1];
    }
    --store->live.figure_count;
    return GEO_OK;
}

/* --------------------------------------------------------- transazioni */

geo_status geo_store_tx_begin(geo_store *store)
{
    if (store == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (store->tx_active) {
        return GEO_ERR_INVALID_ARG;
    }
    store->snapshot = store->live;
    store->tx_active = true;
    return GEO_OK;
}

geo_status geo_store_tx_commit(geo_store *store)
{
    if (store == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (!store->tx_active) {
        return GEO_ERR_INVALID_ARG;
    }
    store->tx_active = false;
    return GEO_OK;
}

geo_status geo_store_tx_rollback(geo_store *store)
{
    if (store == NULL) {
        return GEO_ERR_INVALID_ARG;
    }
    if (!store->tx_active) {
        return GEO_ERR_INVALID_ARG;
    }
    store->live = store->snapshot;
    store->tx_active = false;
    return GEO_OK;
}
