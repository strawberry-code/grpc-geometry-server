/*
 * geo_services.h — superficie dei servizi gRPC del server geometrie 3D (E10).
 *
 * Definisce la struttura dell'adapter C++17 (B07) che collega il dominio C alla
 * API gRPC C++ (A13): i quattro servizi Auth, Points, Figures e Geometry di E01,
 * con metodi esclusivamente gRPC unary e nessun endpoint HTTP REST (vincolo E10).
 *
 * Stratificazione del ramo E (E01/E03/E05/E07/E09):
 *
 *   protobuf (codegen E14)  ->  mirror C (geo_contract_*)  ->  dominio geo
 *                                                              (geo_points, geo_figures)
 *
 * Questo header è il CONTRATTO del livello centrale: gli handler lavorano sui
 * mirror C delle richieste (geo_contract_*, definiti in E03/E05/E07/E09) e sui
 * record del dominio come risposta (geo_point_record, geo_figure_record), senza
 * dipendere dai tipi generati da protoc. protoc e grpc_cpp_plugin non sono
 * installati (installazione a B11, generazione a E14): questo livello è la forma
 * in cui la superficie dei servizi è definita e unit-testable senza codegen
 * (A14, piramide dei test), esattamente come le suite contract_* di E03-E09.
 *
 * Il mapping fra messaggi protobuf e mirror C / record di dominio è documentato
 * per ogni RPC qui sotto; la traduzione vera vive nell'adapter gRPC generato
 * (B07/E14), fuori da questo header.
 *
 * Header C++-only (usa namespace e reference): non è pensato per essere incluso
 * da codice C. Gli header C del dominio sono inclusi dentro `extern "C"` perché
 * i relativi .c sono compilati come C (linkage C): senza il wrapper un consumer
 * C++ risolverebbe i simboli con mangling C++ e il link fallirebbe.
 */

#ifndef GEO_SERVICES_H
#define GEO_SERVICES_H

#include <stddef.h> /* size_t */
#include <stdint.h> /* uint32_t, uint64_t */

extern "C" {
#include "geo_common.h"           /* geo_owner_id, geo_status (A07/A09) */
#include "geo_contract_coords.h"  /* geo_contract_coords (E03) */
#include "geo_contract_figures.h" /* geo_contract_figure, geo_contract_face,
                                   * geo_contract_color (E05) */
#include "geo_contract_colors.h"  /* geo_contract_set_figure_color/set_face_color (E07) */
#include "geo_contract_auth.h"    /* geo_contract_register/login_request (E09) */
#include "geo_auth.h"             /* geo_auth_register (F06), GEO_AUTH_ITERATIONS_DEFAULT */
#include "geo_figures.h"          /* geo_figures, geo_figure_record, geo_figure_id */
#include "geo_points.h"           /* geo_points, geo_point_record, geo_point_id */
#include "geo_session.h"          /* geo_session: store sessioni/token (F08) */
#include "geo_store.h"            /* geo_store: porta repository (D01) */
}

namespace geo {
namespace svc {

/*
 * Contesto del servizio: i servizi di dominio e la porta repository che gli
 * handler consumano. Non possiede i puntatori: il processo server (B07) crea i
 * servizi nel main e li passa per puntatore a ogni chiamata. La concorrenza vive
 * al confine C++ (B07); il dominio è a thread singolo (STANDARD-C.md §1), quindi
 * il contesto non richiede lock.
 */
struct service_context {
    geo_points *points;   /* registro punti (C04) */
    geo_figures *figures; /* registro figure (C10/C12/C20) */
    geo_store *store;     /* porta repository (D01): utenti, punti, figure */
    geo_session *sessions; /* store sessioni/token (F08): auth_login emette, F10 valida */
};

/*
 * Autenticazione e ownership (A09, A10; guardie F10/F12).
 *
 * - Il servizio Auth (Register/Login) è l'unico anonimo: nessuna guardia.
 * - Ogni altra RPC è protetta: il client presenta `authorization: Bearer <token>`
 *   nei metadata gRPC. L'interceptor F10, registrato al confine del server (B07),
 *   estrae il token, lo valida contro lo store dei token (A10) e risolve l'id
 *   canonico geo_owner_id, che inietta nel contesto gRPC. Token assente,
 *   malformato, sconosciuto o scaduto: UNAUTHENTICATED, senza eseguire
 *   l'operazione (UC-16).
 * - L'adapter gRPC generato (B07/E14) estrae l'id dal contesto e, per le RPC
 *   che targetizzano una risorsa per id, chiama la guardia di ownership F12
 *   PRIMA dell'handler: risolve la risorsa, confronta record.owner con l'id dal
 *   contesto e su mismatch risponde NOT_FOUND (anti-enumerazione A09), identica
 *   all'id inesistente, senza invocare l'handler. L'ordine è fisso
 *   (A09): autenticazione, risoluzione e ownership, validazione di dominio,
 *   mutazione o calcolo.
 * - Gli handler che CREANO una risorsa (point_create, figure_create) ricevono
 *   owner dal contesto e lo scrivono nel record. Gli handler che mutano o
 *   calcolano per id NON ricevono owner: la verifica è già avvenuta in F12.
 * - Gli errori di dominio (geo_status) tornano come valore; la tabella di
 *   mapping geo_status -> status gRPC con messaggio sicuro è di E11/E12, il
 *   cambio di protocollo (protobuf -> mirror C e record -> protobuf) di E14.
 *   UNAUTHENTICATED non è mai prodotto qui: lo produce l'interceptor F10.
 */

/* ------------------------------------------------------------------ Auth */
/*
 * RPC Auth.Register (UC-01, anonima). RegisterRequest{username (string),
 * password (bytes)} -> geo_contract_register_request.
 *
 * Wiring: delega a geo_auth_register (F06, src/geo/geo_auth_register.c), che
 * valida lo schema delle credenziali (A10: username via geo_auth_validate_username,
 * password 8..128 byte), verifica l'univocità dello username (duplicato ->
 * GEO_ERR_CONFLICT, mappato su ALREADY_EXISTS da E12), assegna l'id opaco,
 * deriva PBKDF2 (F04, count GEO_AUTH_ITERATIONS_DEFAULT) e persiste il record
 * {id, username, password_hash} nel repository. Nessuna password in chiaro
 * attraversa questo handler verso lo store (D03/D14).
 *
 * Response: RegisterResponse.user_id.value <- out_user_id.value. Nessun token
 * alla registrazione (A10).
 */
geo_status auth_register(service_context &ctx,
                         const geo_contract_register_request &req,
                         geo_owner_id &out_user_id);

/*
 * RPC Auth.Login (UC-02, anonima). LoginRequest{username, password} ->
 * geo_contract_login_request.
 *
 * Wiring: geo_contract_login(&req, store) valida lo schema e le credenziali con
 * esito uniforme (password errata e username inesistente indistinguibili,
 * anti-enumerazione A10: GEO_ERR_NOT_FOUND su entrambi, mappato su
 * UNAUTHENTICATED da E12). Il token opaco (32 byte casuali in hex, 64 caratteri,
 * TTL 24 h, store in memoria) è prodotto da F08: qui c'è la superficie.
 *
 * Response: LoginResponse.token <- out_token, buffer di almeno
 * GEO_SVC_TOKEN_BUF_LEN byte (64 caratteri + terminatore, A10).
 */
#define GEO_SVC_TOKEN_HEX_LEN 64
#define GEO_SVC_TOKEN_BUF_LEN (GEO_SVC_TOKEN_HEX_LEN + 1)
geo_status auth_login(service_context &ctx,
                      const geo_contract_login_request &req,
                      char *out_token);

/* --------------------------------------------------------------- Points */
/*
 * RPC Points.CreatePoint (UC-03, protetta). CreatePointRequest.coords ->
 * geo_contract_coords (present = 1: il campo coords è un message field, la sua
 * assenza sul filo è un rifiuto, E02).
 *
 * Wiring: geo_contract_coords_to_point (E03) valida le coordinate finite al
 * confine (A06: NaN/±Inf rifiutate) e produce il geo_point; geo_points_create
 * assegna l'id opaco, scrive owner nel record e registra il punto.
 *
 * Response: CreatePointResponse.point{point_id, coords} <- out (senza owner: non
 * viaggia sul filo, A09).
 */
geo_status point_create(service_context &ctx,
                        const geo_contract_coords &coords,
                        geo_owner_id owner,
                        geo_point_record &out);

/*
 * RPC Points.MovePoint (UC-04, protetta). MovePointRequest{point_id, coords} ->
 * geo_point_id + geo_contract_coords.
 *
 * Wiring: geo_contract_coords_to_point valida le nuove coordinate; la mutazione
 * di spostamento (id immutabile, A04) è del servizio geo_points di C05/C06, non
 * ancora presente nel dominio quando E10 chiude: l'implementazione di questo
 * handler è a valle (C05/C06), qui resta la firma del contratto. La topologia
 * delle figure referenzianti non è riconvalidata allo spostamento (A04): la
 * degenerazione emerge al calcolo.
 *
 * Response: MovePointResponse.point <- out (stato corrente con le nuove
 * coordinate).
 */
geo_status point_move(service_context &ctx,
                      geo_point_id id,
                      const geo_contract_coords &coords,
                      geo_point_record &out);

/*
 * RPC Points.DeletePoint (UC-05, protetta). DeletePointRequest.point_id ->
 * geo_point_id.
 *
 * Wiring: geo_points_delete(ctx.points, ctx.figures, id) (C08): rimozione
 * protetta (A04) — un punto referenziato da almeno una faccia è rifiutato senza
 * effetti collaterali. Id inesistente: GEO_ERR_NOT_FOUND. L'ownership del punto
 * è verificata da F12 prima dell'handler.
 *
 * Response: DeletePointResponse{} (messaggio vuoto del package, E13).
 */
geo_status point_delete(service_context &ctx, geo_point_id id);

/* ------------------------------------------------------------- Figures */
/*
 * RPC Figures.CreateFigure (UC-07, protetta). CreateFigureRequest.label (string
 * proto3, "" = assente) -> const char* label.
 *
 * Wiring: geo_figures_create (C10) valida la label (non vuota, al più
 * GEO_FIGURE_LABEL_MAX), assegna l'id, scrive owner nel record e crea la figura
 * vuota (zero facce, nessun colore). La superficie del messaggio CreateFigure
 * porta solo la label: l'adapter figure_apply di E05 serve il messaggio Figure
 * completo (usato quando il filo trasporta una figura intera), qui il filo
 * trasporta solo la label, quindi il wiring è diretto a geo_figures_create.
 *
 * Response: CreateFigureResponse.figure <- out (figura vuota con id assegnato).
 */
geo_status figure_create(service_context &ctx,
                         const char *label,
                         geo_owner_id owner,
                         geo_figure_record &out);

/*
 * RPC Figures.AddFace (UC-08, protetta). AddFaceRequest{figure_id, face} ->
 * geo_figure_id + geo_contract_face.
 *
 * Wiring: geo_figures_add_face (C12) valida riferimenti, vertici duplicati,
 * collinearità (A06) e ownership figura-punto (A09) e aggiunge la faccia
 * preservando l'ordine. Se la faccia porta un override di colore (proto Face.color,
 * UC-15, A08), lo si applica dopo l'aggiunta sull'indice della faccia appena
 * creata, via geo_contract_set_face_color (E07). L'ownership della figura è di
 * F12 prima dell'handler.
 *
 * Response: AddFaceResponse.figure <- out (stato corrente della figura).
 */
geo_status figure_add_face(service_context &ctx,
                           geo_figure_id figure,
                           const geo_contract_face &face,
                           geo_figure_record &out);

/*
 * RPC Figures.SetFigureColor (UC-14, protetta). SetFigureColorRequest{figure_id,
 * color} -> geo_figure_id + geo_contract_color.
 *
 * Wiring: geo_contract_set_figure_color (E07) valida i canali [0,255] al confine
 * e delega a geo_figures_set_color (C20). Figura inesistente: GEO_ERR_NOT_FOUND.
 *
 * Response: SetFigureColorResponse.figure <- out (stato corrente).
 */
geo_status figure_set_color(service_context &ctx,
                            geo_figure_id figure,
                            const geo_contract_color &color,
                            geo_figure_record &out);

/*
 * RPC Figures.SetFaceColor (UC-15, protetta). SetFaceColorRequest{figure_id,
 * face_index, color}. La faccia è targetizzata per indice nell'array della
 * figura: il dominio non ha un id di faccia (A08, debito dichiarato).
 *
 * Wiring: geo_contract_set_face_color (E07) valida i canali [0,255] e delega a
 * geo_figures_set_face_color (C20). Faccia inesistente: GEO_ERR_NOT_FOUND.
 *
 * Response: SetFaceColorResponse.figure <- out (stato corrente).
 */
geo_status figure_set_face_color(service_context &ctx,
                                 geo_figure_id figure,
                                 uint32_t face_index,
                                 const geo_contract_color &color,
                                 geo_figure_record &out);

/* ------------------------------------------------------------ Geometry */
/*
 * RPC Geometry.ComputeArea (UC-12, protetta). ComputeAreaRequest.figure_id ->
 * geo_figure_id.
 *
 * Wiring: dopo ownership (F12), geo_figures_validate_topology (C13/C14) e il
 * calcolo dell'area superficiale (C17/C18). Figura degenere: GEO_ERR_DEGENERATE;
 * topologia non valida: GEO_ERR_TOPOLOGY; risultato non finito: GEO_ERR_OVERFLOW
 * (A06). L'implementazione del calcolo non è ancora nel dominio quando E10
 * chiude: qui resta la firma del contratto, il wiring arriva con C13-C18.
 *
 * Response: ComputeAreaResponse.area <- out_area.
 */
geo_status compute_area(service_context &ctx,
                        geo_figure_id figure,
                        double &out_area);

/*
 * RPC Geometry.ComputeVolume (UC-13, protetta). ComputeVolumeRequest.figure_id.
 *
 * Wiring: geo_figures_validate_topology (C13/C14) e il calcolo del volume
 * (C15/C16). Figura piana aperta (triangolo): GEO_ERR_VOLUME_NOT_COMPUTABLE
 * (A05/A07); topologia non valida: GEO_ERR_TOPOLOGY. Implementazione a valle
 * (C15/C16).
 *
 * Response: ComputeVolumeResponse.volume <- out_volume.
 */
geo_status compute_volume(service_context &ctx,
                          geo_figure_id figure,
                          double &out_volume);

} /* namespace svc */
} /* namespace geo */

#endif /* GEO_SERVICES_H */
