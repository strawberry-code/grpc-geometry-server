#ifndef GEO_CONTRACT_STATUS_H
#define GEO_CONTRACT_STATUS_H

#include <stddef.h> /* size_t */

#include "geo_common.h" /* geo_status: catalogo errori di dominio (A07) */

/*
 * Mirror testabile dello status gRPC (E11/E12). Il protobuf non è ancora
 * compilabile (installazione a B11, generazione a E14): l'adapter non può usare
 * grpc::StatusCode, quindi il contratto di mapping esprime lo status come enum C
 * con gli stessi valori numerici del canone google/rpc/code.proto. E12 può
 * mappare il mirror sul tipo gRPC reale con un cast numerico senza ambiguità, e
 * il livello unit resta testabile senza codegen (A14).
 *
 * L'enum contiene solo i codici della tabella di mapping del dominio (A07):
 * OK, INVALID_ARGUMENT, NOT_FOUND, RESOURCE_EXHAUSTED, FAILED_PRECONDITION,
 * ABORTED, OUT_OF_RANGE. I codici del layer auth (ALREADY_EXISTS=6 per la
 * registrazione duplicata, UNAUTHENTICATED=16 per il login, E10/A10) non sono
 * errori del dominio geometrico: se E12 li implementa nello stesso modulo li
 * aggiunge qui senza cambiare i valori esistenti. Il numero canonico di ogni
 * valore è un vincolo di contratto: l'allineamento a google/rpc/code.proto è
 * verificato dalla suite contract_status (test_mirror_allineato_al_canone).
 * L'header è incluso anche dal layer C++ (E14), quindi resta senza costrutti
 * C11-only (_Static_assert) che sotto -Wpedantic darebbero warning in C++.
 */
typedef enum geo_grpc_status {
    GEO_GRPC_OK = 0,
    GEO_GRPC_INVALID_ARGUMENT = 3,
    GEO_GRPC_NOT_FOUND = 5,
    GEO_GRPC_RESOURCE_EXHAUSTED = 8,
    GEO_GRPC_FAILED_PRECONDITION = 9,
    GEO_GRPC_ABORTED = 10,
    GEO_GRPC_OUT_OF_RANGE = 11,
} geo_grpc_status;

/*
 * Adapter mapping errore di dominio -> status gRPC + messaggio sicuro (E12).
 * Implementa la tabella di A07; l'enum geo_status è in geo_common.h.
 *
 *   geo_status                  -> geo_grpc_status         messaggio al client
 *   GEO_OK                        GEO_GRPC_OK               "" (nessuno, A07)
 *   GEO_ERR_INVALID_ARG           GEO_GRPC_INVALID_ARGUMENT "argomento non valido"
 *   GEO_ERR_NOT_FOUND             GEO_GRPC_NOT_FOUND        "risorsa non trovata"
 *   GEO_ERR_FOREIGN_OWNER         GEO_GRPC_NOT_FOUND        identico a NOT_FOUND
 *                                                           (collasso A09, byte per byte)
 *   GEO_ERR_CAPACITY              GEO_GRPC_RESOURCE_EXHAUSTED "risorse esaurite"
 *   GEO_ERR_DEGENERATE            GEO_GRPC_INVALID_ARGUMENT "figura degenere"
 *   GEO_ERR_TOPOLOGY              GEO_GRPC_FAILED_PRECONDITION "topologia non valida"
 *   GEO_ERR_VOLUME_NOT_COMPUTABLE GEO_GRPC_FAILED_PRECONDITION "volume non calcolabile"
 *   GEO_ERR_OVERFLOW              GEO_GRPC_OUT_OF_RANGE    "valore fuori dal range rappresentabile"
 *   GEO_ERR_CONFLICT              GEO_GRPC_ABORTED         "conflitto di modifica"
 *
 * I messaggi sono stringhe fisse, generiche e documentate, una per status: mai
 * dettagli interni (id, owner, stato del registro), mai interpolazione (A07,
 * politica dei messaggi; A02 UC-19). Su GEO_OK il messaggio è vuoto: nessuno
 * status di errore da comunicare.
 *
 * out_msg riceve sempre una stringa NUL-terminata quando out_msg != NULL e
 * out_msg_cap > 0. out_msg NULL o out_msg_cap 0 sono errori di programmazione
 * -> GEO_GRPC_INVALID_ARGUMENT (STANDARD-C.md §4); il contenuto di out_msg non
 * è specificato in quel caso.
 */
geo_grpc_status geo_contract_status_to_grpc(geo_status st,
                                            char *out_msg,
                                            size_t out_msg_cap);

#endif /* GEO_CONTRACT_STATUS_H */
