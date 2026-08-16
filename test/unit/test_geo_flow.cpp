/*
 * test_geo_flow.cpp — suite unit del flusso geometrico end-to-end attraverso il
 * layer di servizio (nodo F13, coppia RED di F14).
 *
 * Il flusso geometrico del ramo C (A02: crea punti -> crea figura -> aggiungi
 * facce -> colora -> calcola area/volume) è verificato qui AL LIVELLO DI
 * SERVIZIO (geo_services.h, E10): gli handler C++ che l'adapter gRPC (B07/E14)
 * consumerà, con il wiring contratto -> dominio documentato per RPC. gRPC non è
 * installato (B11), quindi lo stesso scenario diventerà l'integration F-F
 * (test/integration) quando il codegen (E14) arriva; qui resta il livello unit
 * della piramide (A14).
 *
 * Le guardie di confine sono esercitate come le consumerà l'adapter (A09, A15):
 *   - autenticazione (F10, geo_auth_check_context) PRIMA dell'handler, con
 *     scope PROTECTED per ogni RPC non anonima: token assente, malformato o
 *     sconosciuto -> GEO_ERR_NOT_FOUND (UNAUTHENTICATED al filo), nessuna
 *     esecuzione (invariante X3);
 *   - ownership (F12, geo_owner_guard_figure) PRIMA degli handler per-id:
 *     risorsa altrui e id inesistente rispondono identici con GEO_ERR_NOT_FOUND
 *     (anti-enumerazione M2.1), l'handler NON viene invocato;
 *   - gli handler di creazione ricevono l'owner risolto dal token (A09).
 * La suite compone i servizi di dominio (geo_points, geo_figures) con le
 * guardie come farà l'adapter, provando la catena completa: le mutazioni
 * passano e lo stato finale si legge dalle risposte (A02).
 *
 * Stato RED atteso con lo stub di F13 (compute_area/compute_volume in
 * geo_services.cpp che restituiscono sempre GEO_ERR_INVALID_ARG): falliscono
 * per asserzione i test che esigono il calcolo (area e volume del cubo, area
 * del triangolo) e quelli che esigono i codici specifici di F14
 * (VOLUME_NOT_COMPUTABLE sulla figura piana, TOPOLOGY sulla mesh aperta).
 * Passano già la costruzione del flusso (punti, figura, facce, colori) e le
 * guardie (auth richiesta, ownership, id inesistente). F14 implementa il
 * wiring geometrico in place per portare la suite a verde.
 *
 * Perché C++: il layer di servizio (geo_services.h) è C++-only (namespace e
 * reference), quindi questa è la prima suite C++ del progetto. Compila
 * geo_services.cpp insieme al test: il wiring è testato come fonte, al livello
 * unit della piramide A14, senza dipendere dal target transport (B07 lo
 * compila, ma il suo link gRPC è gatediato su B11: qui il livello unit resta
 * eseguibile senza grpc).
 * Gli header C del dominio sono inclusi dentro `extern "C"` (linkage C, come in
 * geo_services.h); geo_services.h resta fuori (è C++).
 *
 * Runner: main() con UNITY_BEGIN()/RUN_TEST()/UNITY_END(), schema di tutte le
 * suite. setUp/tearDown dichiarati prima di essere definiti per coerenza con le
 * suite C. Isolamento: ogni test apre registri, store e sessioni freschi.
 */

#include "unity.h"

extern "C" {
#include "geo_common.h"    /* geo_status (A07), geo_owner_id (A09) */
#include "geo_points.h"    /* geo_points, geo_point_record (C04) */
#include "geo_figures.h"   /* geo_figures, geo_figure_record (C10) */
#include "geo_session.h"   /* geo_session_issue (F08): emissione token */
#include "geo_auth_guard.h"  /* geo_auth_check_context (F10) */
#include "geo_owner_guard.h" /* geo_owner_guard_figure (F12) */
#include "geo_store.h"     /* geo_store: porta repository (D01) */
}

#include "geo_services.h"  /* geo::svc::service_context + handler (E10/F08) */

#include <cstdio>  /* std::snprintf: composizione header Bearer (A10) */
#include <ctime>   /* time_t: orologio del TTL (F08) */

void setUp(void);
void tearDown(void);

/* I due attori dello scenario (A09/A15): A possiede le risorse, B è l'utente
 * estraneo che tenta di accedervi. */
#define OWNER_A_VALUE 1001u
#define OWNER_B_VALUE 2002u

/* Orologio controllato (A15 O3.1): i token emessi a NOW sono validi (entro il
 * TTL di 24 h) per tutta la durata della suite. */
static const time_t NOW = 1000000;

/* Registri di servizio e porta repository, freschi per ogni test (setUp). */
static geo_points pts;     /* registro punti (C04) */
static geo_figures figs;   /* registro figure (C10/C12/C20) */
static geo_store *store;   /* porta repository (D01), backend fake (D03) */
static geo_session *sessions; /* store sessioni/token (F08) */

/* Header Authorization "Bearer <token>" degli attori (A09/A10), composti in
 * setUp con i token emessi da geo_session_issue. */
static char bearer_a[GEO_SESSION_TOKEN_BUF_LEN + sizeof("Bearer ")];
static char bearer_b[GEO_SESSION_TOKEN_BUF_LEN + sizeof("Bearer ")];

/* ---------------------------------------------------------------- helper */

/* Emette un token per l'utente uid_value (F08) e compone l'header Authorization
 * "Bearer <token>" in header_out (A09/A10). Usato in setUp per i due attori. */
static void issue_actor(uint64_t uid_value, char *header_out, size_t header_cap)
{
    geo_owner_id uid;
    char token[GEO_SESSION_TOKEN_BUF_LEN];

    uid.value = uid_value;
    TEST_ASSERT_EQUAL(GEO_OK,
                      geo_session_issue(sessions, uid, NOW, token, sizeof token));
    std::snprintf(header_out, header_cap, "Bearer %s", token);
}

void setUp(void)
{
    geo_points_init(&pts);
    geo_figures_init(&figs);
    store = geo_store_create(NULL);
    TEST_ASSERT_NOT_NULL(store);
    sessions = geo_session_create();
    TEST_ASSERT_NOT_NULL(sessions);

    issue_actor(OWNER_A_VALUE, bearer_a, sizeof bearer_a);
    issue_actor(OWNER_B_VALUE, bearer_b, sizeof bearer_b);
}

void tearDown(void)
{
    geo_session_destroy(sessions);
    geo_store_destroy(store);
}

/* Contesto del servizio (E10): i registri e la porta che gli handler
 * consumano. Non possiede i puntatori: il fixture li tiene in vita. */
static geo::svc::service_context make_ctx(void)
{
    geo::svc::service_context ctx;

    ctx.points = &pts;
    ctx.figures = &figs;
    ctx.store = store;
    ctx.sessions = sessions;
    return ctx;
}

/*
 * Contratto di aggancio F10/F12 (adapter gRPC B07/E14): la guardia di
 * autenticazione è chiamata PRIMA di ogni handler protetto e risolve l'id
 * canonico; per le RPC per-id la guardia di ownership è chiamata PRIMA
 * dell'handler. Solo su GEO_OK l'operazione viene eseguita. Le funzioni
 * guarded_* scrivono in *ran 1 se l'handler è stato invocato, 0 se rifiutato
 * prima dell'esecuzione (invariante X3).
 */

static geo_status guarded_point_create(const char *auth_header, double x,
                                       double y, double z,
                                       geo_point_record *out, int *ran)
{
    geo_owner_id owner;
    geo_status st;

    st = geo_auth_check_context(sessions, GEO_AUTH_SCOPE_PROTECTED,
                                auth_header, NOW, &owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    *ran = 1;
    geo_contract_coords coords = { 1, x, y, z };
    geo::svc::service_context ctx = make_ctx();
    return geo::svc::point_create(ctx, coords, owner, *out);
}

static geo_status guarded_figure_create(const char *auth_header, const char *label,
                                        geo_figure_record *out, int *ran)
{
    geo_owner_id owner;
    geo_status st;

    st = geo_auth_check_context(sessions, GEO_AUTH_SCOPE_PROTECTED,
                                auth_header, NOW, &owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    *ran = 1;
    geo::svc::service_context ctx = make_ctx();
    return geo::svc::figure_create(ctx, label, owner, *out);
}

static geo_status guarded_figure_add_face(const char *auth_header,
                                          geo_figure_id fid,
                                          const geo_contract_face &face,
                                          geo_figure_record *out, int *ran)
{
    geo_owner_id owner;
    geo_status st;

    st = geo_auth_check_context(sessions, GEO_AUTH_SCOPE_PROTECTED,
                                auth_header, NOW, &owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    st = geo_owner_guard_figure(&figs, fid, owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    *ran = 1;
    geo::svc::service_context ctx = make_ctx();
    return geo::svc::figure_add_face(ctx, fid, face, *out);
}

static geo_status guarded_figure_set_color(const char *auth_header,
                                           geo_figure_id fid,
                                           const geo_contract_color &color,
                                           geo_figure_record *out, int *ran)
{
    geo_owner_id owner;
    geo_status st;

    st = geo_auth_check_context(sessions, GEO_AUTH_SCOPE_PROTECTED,
                                auth_header, NOW, &owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    st = geo_owner_guard_figure(&figs, fid, owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    *ran = 1;
    geo::svc::service_context ctx = make_ctx();
    return geo::svc::figure_set_color(ctx, fid, color, *out);
}

static geo_status guarded_figure_set_face_color(const char *auth_header,
                                                geo_figure_id fid,
                                                uint32_t face_index,
                                                const geo_contract_color &color,
                                                geo_figure_record *out, int *ran)
{
    geo_owner_id owner;
    geo_status st;

    st = geo_auth_check_context(sessions, GEO_AUTH_SCOPE_PROTECTED,
                                auth_header, NOW, &owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    st = geo_owner_guard_figure(&figs, fid, owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    *ran = 1;
    geo::svc::service_context ctx = make_ctx();
    return geo::svc::figure_set_face_color(ctx, fid, face_index, color,
                                           *out);
}

static geo_status guarded_compute_area(const char *auth_header, geo_figure_id fid,
                                       double *out_area, int *ran)
{
    geo_owner_id owner;
    geo_status st;

    st = geo_auth_check_context(sessions, GEO_AUTH_SCOPE_PROTECTED,
                                auth_header, NOW, &owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    st = geo_owner_guard_figure(&figs, fid, owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    *ran = 1;
    geo::svc::service_context ctx = make_ctx();
    return geo::svc::compute_area(ctx, fid, *out_area);
}

static geo_status guarded_compute_volume(const char *auth_header, geo_figure_id fid,
                                         double *out_volume, int *ran)
{
    geo_owner_id owner;
    geo_status st;

    st = geo_auth_check_context(sessions, GEO_AUTH_SCOPE_PROTECTED,
                                auth_header, NOW, &owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    st = geo_owner_guard_figure(&figs, fid, owner);
    if (st != GEO_OK) {
        *ran = 0;
        return st;
    }
    *ran = 1;
    geo::svc::service_context ctx = make_ctx();
    return geo::svc::compute_volume(ctx, fid, *out_volume);
}

/* -------------------------------------------------------- costruzioni */

/* Crea gli 8 punti del cubo unitario di A (id in recs[0..7]). Coordinate e
 * ordine del pattern C15: base z=0, top z=1. */
static void crea_punti_cubo(geo_point_record recs[8])
{
    static const double c[8][3] = {
        { 0.0, 0.0, 0.0 }, { 1.0, 0.0, 0.0 }, { 1.0, 1.0, 0.0 }, { 0.0, 1.0, 0.0 },
        { 0.0, 0.0, 1.0 }, { 1.0, 0.0, 1.0 }, { 1.0, 1.0, 1.0 }, { 0.0, 1.0, 1.0 }
    };
    int ran = 0;
    int i;

    for (i = 0; i < 8; ++i) {
        TEST_ASSERT_EQUAL(GEO_OK,
            guarded_point_create(bearer_a, c[i][0], c[i][1], c[i][2],
                                 &recs[i], &ran));
    }
}

/* Aggiunge alla figura il quad (v[a],v[b],v[c],v[d]) come faccia orientata
 * (A03: l'ordine dei vertici è l'orientamento). */
static void cubo_faccia(geo_figure_id fid, const geo_point_record recs[8],
                        int a, int b, int c, int d)
{
    geo_contract_face face;
    geo_figure_record out;
    int ran = 0;

    face.vertex_count = 4;
    face.vertex_ids[0] = recs[a].id.value;
    face.vertex_ids[1] = recs[b].id.value;
    face.vertex_ids[2] = recs[c].id.value;
    face.vertex_ids[3] = recs[d].id.value;
    face.has_color = 0;
    face.color.r = 0;
    face.color.g = 0;
    face.color.b = 0;
    TEST_ASSERT_EQUAL(GEO_OK,
        guarded_figure_add_face(bearer_a, fid, face, &out, &ran));
}

/* Costruisce il cubo unitario chiuso (6 facce orientate, normali uscenti) di
 * A: riferimento di topologia valida SOLID (A03). */
static void crea_cubo(geo_figure_record *fig)
{
    geo_point_record recs[8];
    int ran = 0;

    crea_punti_cubo(recs);
    TEST_ASSERT_EQUAL(GEO_OK, guarded_figure_create(bearer_a, "cubo", fig, &ran));
    cubo_faccia(fig->id, recs, 0, 3, 2, 1); /* base z=0,   n=(0,0,-1) */
    cubo_faccia(fig->id, recs, 4, 5, 6, 7); /* top  z=1,   n=(0,0, 1) */
    cubo_faccia(fig->id, recs, 0, 1, 5, 4); /* y=0,        n=(0,-1,0) */
    cubo_faccia(fig->id, recs, 2, 3, 7, 6); /* y=1,        n=(0, 1,0) */
    cubo_faccia(fig->id, recs, 0, 4, 7, 3); /* x=0,        n=(-1,0,0) */
    cubo_faccia(fig->id, recs, 1, 2, 6, 5); /* x=1,        n=( 1,0,0) */
}

/* Cubo senza la faccia top: bordo aperto su mesh non planare, topologia non
 * valida (GEO_ERR_TOPOLOGY, pattern C15). */
static void crea_cubo_aperto(geo_figure_record *fig)
{
    geo_point_record recs[8];
    int ran = 0;

    crea_punti_cubo(recs);
    TEST_ASSERT_EQUAL(GEO_OK, guarded_figure_create(bearer_a, "cubo aperto",
                                                    fig, &ran));
    cubo_faccia(fig->id, recs, 0, 3, 2, 1);
    cubo_faccia(fig->id, recs, 0, 1, 5, 4);
    cubo_faccia(fig->id, recs, 2, 3, 7, 6);
    cubo_faccia(fig->id, recs, 0, 4, 7, 3);
    cubo_faccia(fig->id, recs, 1, 2, 6, 5);
}

/* Costruisce il triangolo unitario di A (v0=(0,0,0), v1=(1,0,0), v2=(0,1,0)):
 * figura piana aperta non degenere, area 1/2, volume non calcolabile
 * (A03/A05/A07). */
static void crea_triangolo(geo_figure_record *fig)
{
    geo_point_record p[3];
    geo_contract_face face;
    geo_figure_record out;
    int ran = 0;
    int i;

    TEST_ASSERT_EQUAL(GEO_OK, guarded_point_create(bearer_a, 0.0, 0.0, 0.0,
                                                   &p[0], &ran));
    TEST_ASSERT_EQUAL(GEO_OK, guarded_point_create(bearer_a, 1.0, 0.0, 0.0,
                                                   &p[1], &ran));
    TEST_ASSERT_EQUAL(GEO_OK, guarded_point_create(bearer_a, 0.0, 1.0, 0.0,
                                                   &p[2], &ran));
    TEST_ASSERT_EQUAL(GEO_OK, guarded_figure_create(bearer_a, "triangolo",
                                                    fig, &ran));

    face.vertex_count = 3;
    for (i = 0; i < 3; ++i) {
        /* p[i] è riempito dai guarded_point_create sopra (assert GEO_OK per
         * ognuno). clang-analyzer non modella l'abort del macro TEST_ASSERT_EQUAL
         * e percorre il path in cui un create fallisce e p[i].id.value resta non
         * inizializzato: falso positivo. */
        face.vertex_ids[i] = p[i].id.value; // NOLINT(clang-analyzer-core.uninitialized.Assign)
    }
    face.has_color = 0;
    face.color.r = 0;
    face.color.g = 0;
    face.color.b = 0;
    TEST_ASSERT_EQUAL(GEO_OK,
        guarded_figure_add_face(bearer_a, fig->id, face, &out, &ran));
}

/* --------------------------------------------------------------- test */

/* Il flusso completo del ramo C attraverso il layer di servizio: punti ->
 * figura -> facce -> colori. Lo stato finale si legge dalle risposte e dal
 * registro (A02). La costruzione passa con lo stub: solo il calcolo è RED. */
static void test_flusso_completo_costruzione(void)
{
    geo_figure_record fig;
    geo_figure_record state;
    geo_contract_color color;
    int ran = 0;

    crea_cubo(&fig);

    /* Colore di figura (UC-14) e override di faccia (UC-15). */
    color.r = 10; color.g = 20; color.b = 30;
    TEST_ASSERT_EQUAL(GEO_OK,
        guarded_figure_set_color(bearer_a, fig.id, color, &state, &ran));
    color.r = 1; color.g = 2; color.b = 3;
    TEST_ASSERT_EQUAL(GEO_OK,
        guarded_figure_set_face_color(bearer_a, fig.id, 0, color, &state, &ran));

    /* Stato finale: 6 facce, colore di figura e override di faccia presenti. */
    TEST_ASSERT_EQUAL(GEO_OK, geo_figures_get(&figs, fig.id, &state));
    TEST_ASSERT_EQUAL_UINT64(6, state.face_count);
    TEST_ASSERT_EQUAL(1, state.has_color ? 1 : 0);
    TEST_ASSERT_EQUAL(1, state.faces[0].has_color ? 1 : 0);
}

/* Il cubo unitario ha area di superficie 6 (A05). RED: lo stub di F13 rifiuta
 * il calcolo, F14 implementa la delega a geo_figures_measure_area. */
static void test_area_cubo_unitario(void)
{
    geo_figure_record fig;
    double area = 0.0;
    int ran = 0;

    crea_cubo(&fig);

    TEST_ASSERT_EQUAL(GEO_OK,
        guarded_compute_area(bearer_a, fig.id, &area, &ran));
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 6.0, area);
}

/* Il cubo unitario ha volume 1 (A05). RED: come sopra per il volume. */
static void test_volume_cubo_unitario(void)
{
    geo_figure_record fig;
    double vol = 0.0;
    int ran = 0;

    crea_cubo(&fig);

    TEST_ASSERT_EQUAL(GEO_OK,
        guarded_compute_volume(bearer_a, fig.id, &vol, &ran));
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 1.0, vol);
}

/* Il triangolo unitario ha area 1/2 (A05): l'area è regolare anche sulle
 * figure piane aperte (A05/A07). RED: lo stub di F13 rifiuta il calcolo. */
static void test_area_figura_piana(void)
{
    geo_figure_record fig;
    double area = 0.0;
    int ran = 0;

    crea_triangolo(&fig);

    TEST_ASSERT_EQUAL(GEO_OK,
        guarded_compute_area(bearer_a, fig.id, &area, &ran));
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 0.5, area);
}

/* Il triangolo, figura piana aperta, non ha volume: GEO_ERR_VOLUME_NOT_COMPUTABLE
 * (A05/A07). RED: lo stub di F13 risponde INVALID_ARG, F14 propaga il codice. */
static void test_volume_figura_piana(void)
{
    geo_figure_record fig;
    double vol = 0.0;
    int ran = 0;

    crea_triangolo(&fig);

    TEST_ASSERT_EQUAL(GEO_ERR_VOLUME_NOT_COMPUTABLE,
        guarded_compute_volume(bearer_a, fig.id, &vol, &ran));
}

/* La mesh aperta (cubo senza la faccia top) ha topologia non valida:
 * GEO_ERR_TOPOLOGY propagato dalla validazione (A03). RED: F14 propaga il
 * codice dalla validazione topologica. */
static void test_errore_topologico_area(void)
{
    geo_figure_record fig;
    double area = 0.0;
    int ran = 0;

    crea_cubo_aperto(&fig);

    TEST_ASSERT_EQUAL(GEO_ERR_TOPOLOGY,
        guarded_compute_area(bearer_a, fig.id, &area, &ran));
}

/* Come sopra per il volume. RED: F14 propaga GEO_ERR_TOPOLOGY. */
static void test_errore_topologico_volume(void)
{
    geo_figure_record fig;
    double vol = 0.0;
    int ran = 0;

    crea_cubo_aperto(&fig);

    TEST_ASSERT_EQUAL(GEO_ERR_TOPOLOGY,
        guarded_compute_volume(bearer_a, fig.id, &vol, &ran));
}

/* UC-16: ogni RPC protetta senza token è rifiutata dalla guardia F10 con esito
 * uniforme (GEO_ERR_NOT_FOUND, UNAUTHENTICATED al filo) e l'handler NON viene
 * invocato (invariante X3). Passa con lo stub. */
static void test_accesso_autenticato_richiesto(void)
{
    geo_figure_id fid = { 1 };
    double area = 0.0;
    int ran = 1;

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
        guarded_compute_area(NULL, fid, &area, &ran));
    TEST_ASSERT_EQUAL(0, ran);
}

/* UC-17: la figura di A tentata da B è rifiutata dalla guardia F12 con
 * NOT_FOUND uniforme (anti-enumerazione M2.1) e il calcolo NON viene eseguito
 * (X3). Passa con lo stub. */
static void test_ownership_figura_altrui(void)
{
    geo_figure_record fig;
    double area = 0.0;
    double vol = 0.0;
    int ran = 0;

    crea_triangolo(&fig); /* figura di A */

    ran = 1;
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
        guarded_compute_area(bearer_b, fig.id, &area, &ran));
    TEST_ASSERT_EQUAL(0, ran);
    ran = 1;
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
        guarded_compute_volume(bearer_b, fig.id, &vol, &ran));
    TEST_ASSERT_EQUAL(0, ran);
}

/* Id mai registrato: la guardia F12 risponde NOT_FOUND (P1.1), identica alla
 * risorsa altrui (anti-enumerazione M2.1). Passa con lo stub. */
static void test_id_inesistente(void)
{
    geo_figure_id fid = { 99999 };
    double area = 0.0;
    double vol = 0.0;
    int ran = 1;

    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
        guarded_compute_area(bearer_a, fid, &area, &ran));
    TEST_ASSERT_EQUAL(0, ran);
    ran = 1;
    TEST_ASSERT_EQUAL(GEO_ERR_NOT_FOUND,
        guarded_compute_volume(bearer_a, fid, &vol, &ran));
    TEST_ASSERT_EQUAL(0, ran);
}

/* ------------------------------------------------------------ runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_flusso_completo_costruzione);
    RUN_TEST(test_area_cubo_unitario);
    RUN_TEST(test_volume_cubo_unitario);
    RUN_TEST(test_area_figura_piana);
    RUN_TEST(test_volume_figura_piana);
    RUN_TEST(test_errore_topologico_area);
    RUN_TEST(test_errore_topologico_volume);
    RUN_TEST(test_accesso_autenticato_richiesto);
    RUN_TEST(test_ownership_figura_altrui);
    RUN_TEST(test_id_inesistente);
    return UNITY_END();
}
