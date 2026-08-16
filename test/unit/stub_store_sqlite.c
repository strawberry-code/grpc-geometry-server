/*
 * Stub minimo del mapping SQLite per la suite di persistenza punto (nodo D04,
 * coppia RED di D05).
 *
 * Compila e linka ogni firma di geo_store.h con un fallimento pulito:
 * geo_store_create restituisce un handle valido (la suite deve raggiungere le
 * asserzioni sulle operazioni, non fermarsi sul create) e ogni altra operazione
 * restituisce GEO_ERR_NOT_FOUND. La suite store_point_sqlite fallisce quindi
 * per asserzione: è lo stato RED che D05 porta a verde implementando il
 * mapping SQLite vero (src/store/geo_store_sqlite.c, che linka la libreria
 * vendored `sqlite` di third_party quando l'amalgamation 3.53.4 di A13 viene
 * vendored in third_party/sqlite).
 *
 * È scaffolding di test, non il backend: nessuna logica, nessuna persistenza,
 * solo simboli per far linkare la suite finché D05 non consegna il mapping.
 */

#include "geo_store.h"

/* Handle opaco: il backend vero definisce la sua struttura (D05). Qui basta
 * un'istanza non NULL che soddisfi il contratto di create. */
struct geo_store {
    int unused;
};

static geo_store g_stub;

geo_store *geo_store_create(const char *path)
{
    (void)path;
    return &g_stub;
}

void geo_store_destroy(geo_store *store)
{
    (void)store;
}

geo_status geo_store_user_insert(geo_store *store, const geo_store_user *user,
                                 geo_store_user *out)
{
    (void)store;
    (void)user;
    (void)out;
    return GEO_ERR_NOT_FOUND;
}

geo_status geo_store_user_find_by_username(geo_store *store, const char *username,
                                           geo_store_user *out)
{
    (void)store;
    (void)username;
    (void)out;
    return GEO_ERR_NOT_FOUND;
}

geo_status geo_store_user_find_by_id(geo_store *store, geo_owner_id id,
                                     geo_store_user *out)
{
    (void)store;
    (void)id;
    (void)out;
    return GEO_ERR_NOT_FOUND;
}

geo_status geo_store_point_insert(geo_store *store, const geo_point_record *point,
                                  geo_store_version *out_version)
{
    (void)store;
    (void)point;
    (void)out_version;
    return GEO_ERR_NOT_FOUND;
}

geo_status geo_store_point_update(geo_store *store, const geo_point_record *point,
                                  geo_store_version expected,
                                  geo_store_version *out_version)
{
    (void)store;
    (void)point;
    (void)expected;
    (void)out_version;
    return GEO_ERR_NOT_FOUND;
}

geo_status geo_store_point_get(geo_store *store, geo_point_id id,
                               geo_point_record *out, geo_store_version *out_version)
{
    (void)store;
    (void)id;
    (void)out;
    (void)out_version;
    return GEO_ERR_NOT_FOUND;
}

geo_status geo_store_point_delete(geo_store *store, geo_point_id id,
                                  geo_store_version expected)
{
    (void)store;
    (void)id;
    (void)expected;
    return GEO_ERR_NOT_FOUND;
}

geo_status geo_store_figure_insert(geo_store *store, const geo_figure_record *figure,
                                   geo_store_version *out_version)
{
    (void)store;
    (void)figure;
    (void)out_version;
    return GEO_ERR_NOT_FOUND;
}

geo_status geo_store_figure_update(geo_store *store, const geo_figure_record *figure,
                                   geo_store_version expected,
                                   geo_store_version *out_version)
{
    (void)store;
    (void)figure;
    (void)expected;
    (void)out_version;
    return GEO_ERR_NOT_FOUND;
}

geo_status geo_store_figure_get(geo_store *store, geo_figure_id id,
                                geo_figure_record *out, geo_store_version *out_version)
{
    (void)store;
    (void)id;
    (void)out;
    (void)out_version;
    return GEO_ERR_NOT_FOUND;
}

geo_status geo_store_figure_delete(geo_store *store, geo_figure_id id,
                                   geo_store_version expected)
{
    (void)store;
    (void)id;
    (void)expected;
    return GEO_ERR_NOT_FOUND;
}

geo_status geo_store_tx_begin(geo_store *store)
{
    (void)store;
    return GEO_ERR_NOT_FOUND;
}

geo_status geo_store_tx_commit(geo_store *store)
{
    (void)store;
    return GEO_ERR_NOT_FOUND;
}

geo_status geo_store_tx_rollback(geo_store *store)
{
    (void)store;
    return GEO_ERR_NOT_FOUND;
}
