/*
 * Stub minimo degli adapter contratto -> layer auth (nodo E08, coppia RED di E09).
 *
 * Compila e linka le firme di geo_contract_register e geo_contract_login
 * restituendo sempre GEO_ERR_INVALID_ARG: la suite contract_auth fallisce per
 * asserzione sui test di accettazione (credenziali valide accettate) e sui test
 * di mapping (duplicato -> GEO_ERR_CONFLICT, credenziali non valide ->
 * GEO_ERR_NOT_FOUND uniforme), mentre i test di rifiuto schema passano già (lo
 * stub non ha percorso di successo). E09 implementa le funzioni vere (validazione
 * schema al confine + mapping nel layer auth) e toglie lo stub dal build,
 * restando su disco come scaffolding di test (pattern D02/D03).
 *
 * È scaffolding di test, non l'adapter: nessuna logica, solo i simboli per far
 * linkare la suite finché E09 non consegna l'implementazione.
 */

#include "geo_contract_auth.h"

geo_status geo_contract_register(const geo_contract_register_request *req,
                                 geo_store *store)
{
    (void)req;
    (void)store;
    return GEO_ERR_INVALID_ARG;
}

geo_status geo_contract_login(const geo_contract_login_request *req,
                              geo_store *store)
{
    (void)req;
    (void)store;
    return GEO_ERR_INVALID_ARG;
}
