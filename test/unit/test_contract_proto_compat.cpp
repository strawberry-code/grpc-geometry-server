/*
 * test_contract_proto_compat.cpp — suite contract di compatibilità protobuf
 * (nodo E13, coppia RED di E14).
 *
 * Contratto (E01, vincolo A13; regole documentate in testa a
 * proto/geometry/v1/common.proto):
 *  - il package è `geometry.v1` per tutto il contratto e ogni file dichiara
 *    `syntax = "proto3"` (mai editions): la versione vive nel namespace e una
 *    futura v2 convive con la v1 senza breaking change;
 *  - le regole di compatibilità proto3 sono vincolo perché gli utenti del
 *    servizio possono essere esterni (A13, A02): non rinominare, rimuovere o
 *    cambiare tipo ai campi esistenti, non riusare i numeri di campo, solo
 *    AGGIUNGERE campi nuovi con numeri nuovi; aggiungere metodi RPC nuovi, non
 *    modificare le firme esistenti. Questa suite è l'enforcement di quelle
 *    regole: uno snapshot dei messaggi (campo -> numero, tipo, cardinalità) e
 *    dei servizi (RPC -> input/output unary) pinnato al contratto iniziale;
 *  - la compatibilità proto3 è verificata sul filo: un messaggio con campi
 *    aggiuntivi sconosciuti al client (server futuro) si deserializza senza
 *    errore e conserva i campi noti (forward compatibility), i campi mancanti
 *    assumono i default di proto3.
 *
 * Il protobuf reale è ora disponibile (B11: protoc 35.1, libreria protobuf):
 * la suite compila i .proto con protoc nel build tree del test e verifica la
 * struttura sugli artefatti generati, senza dipendere dal codegen del target
 * transport (che è di E14). Gli artefatti generati per questa suite sono
 * isolati in una libreria dedicata (contract_proto_gen), fuori dal target
 * transport, così E13 resta eseguibile indipendentemente da E14.
 *
 * Perché C++: la verifica usa la reflection del protobuf C++ (descriptor pool,
 * FileDescriptor, FieldDescriptor), che è C++17 (A13). Suite Unity come le
 * altre, runner con UNITY_BEGIN()/RUN_TEST()/UNITY_END().
 *
 * Prova sul campo (Genchi Genbutsu):
 *  - stato naturale: la suite è GREEN, perché il contratto attuale rispetta le
 *    regole (lo snapshot coincide con i .proto di E01);
 *  - prova RED: con una mutazione controllata del contratto (rinumerazione di
 *    un campo) la suite fallisce per ASSERZIONE (Expected 2 Was 5), non per
 *    errore di compilazione: è la prova che la guardia scatta davvero quando
 *    un campo cambia numero. La mutazione è ripristinata e la suite torna
 *    GREEN. Dettaglio della prova nel ticket E13.
 */

#include "unity.h"

#include "geometry/v1/common.pb.h"
#include "geometry/v1/auth.pb.h"
#include "geometry/v1/points.pb.h"
#include "geometry/v1/figures.pb.h"
#include "geometry/v1/geometry.pb.h"

#include "google/protobuf/descriptor.h"
#include "google/protobuf/descriptor.pb.h" /* FileDescriptorProto completo (CopyTo) */
#include "google/protobuf/message.h"
#include "google/protobuf/unknown_field_set.h"

#include <cstddef> /* size_t */
#include <string>

using google::protobuf::Descriptor;
using google::protobuf::DescriptorPool;
using google::protobuf::FieldDescriptor;
using google::protobuf::FileDescriptor;
using google::protobuf::FileDescriptorProto;
using google::protobuf::MethodDescriptor;
using google::protobuf::ServiceDescriptor;

void setUp(void);
void tearDown(void);

void setUp(void)
{
}

void tearDown(void)
{
}

/* I cinque file del contratto (E01). L'ordine non conta: ogni test li itera
 * per verificare package e sintassi. */
static const char *const g_file_contratto[] = {
    "geometry/v1/common.proto",
    "geometry/v1/auth.proto",
    "geometry/v1/points.proto",
    "geometry/v1/figures.proto",
    "geometry/v1/geometry.proto",
};

/* ---------------------------------------------------------- descriptor pool */

/* FileDescriptor del contratto dal pool dei tipi generati (B11/E13). Il nome
 * registrato è il path relativo alla root di import `proto/` (E14). */
static const FileDescriptor *file_contratto(const char *file)
{
    const FileDescriptor *fd = DescriptorPool::generated_pool()->FindFileByName(file);

    return fd;
}

/* ---------------------------------------------------- package e sintassi */

/* Package `geometry.v1` e sintassi proto3 (mai editions, A13) su ogni file del
 * contratto. La sintassi si legge dal FileDescriptorProto via CopyTo: per i
 * file editions il campo syntax vale "editions", per proto2 "proto2". Questo è
 * l'enforcement diretto del vincolo "syntax = proto3, mai editions". */
static void test_package_geometry_v1_su_tutti_i_file(void)
{
    size_t i;

    for (i = 0; i < sizeof(g_file_contratto) / sizeof(g_file_contratto[0]); ++i) {
        FileDescriptorProto fdp;
        const FileDescriptor *fd = file_contratto(g_file_contratto[i]);

        TEST_ASSERT_NOT_NULL_MESSAGE(fd, g_file_contratto[i]);
        if (fd == NULL) {
            continue; /* l'assert sopra ha già fallito: evita il deref nel loop */
        }
        TEST_ASSERT_EQUAL_STRING("geometry.v1", std::string(fd->package()).c_str());

        fd->CopyTo(&fdp);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("proto3", fdp.syntax().c_str(),
            "il file non dichiara syntax = proto3 (contratto A13/E01)");
    }
}

/* ------------------------------------------------------ campi pinnati */

/* Snapshot del contratto iniziale (E01): per ogni campo il numero, il tipo e la
 * cardinalità attesi. Pinnare (nome, numero, tipo) è l'enforcement delle regole
 * di compatibilità documentate in common.proto: un rinomina, una rimozione, un
 * cambio di tipo o un riuso di numero falliscono qui. Le AGGIUNTE di campi con
 * numeri nuovi NON falliscono: lo snapshot verifica che i campi pinnati esistano
 * e abbiano lo stesso numero/tipo, non che l'insieme sia esattamente quello.
 * tipo_messaggio è il full name del tipo per i campi messaggio, NULL altrimenti. */
struct campo_pinnato {
    const char *file;
    const char *messaggio;
    const char *campo;
    int numero;
    FieldDescriptor::Type tipo;
    const char *tipo_messaggio; /* full name quando tipo == TYPE_MESSAGE */
    int ripetuto;               /* 0 = singolo, 1 = repeated */
};

static const campo_pinnato g_campi_pinnati[] = {
    /* common.proto */
    { "geometry/v1/common.proto", "UserId", "value", 1, FieldDescriptor::TYPE_UINT64, NULL, 0 },
    { "geometry/v1/common.proto", "PointId", "value", 1, FieldDescriptor::TYPE_UINT64, NULL, 0 },
    { "geometry/v1/common.proto", "FigureId", "value", 1, FieldDescriptor::TYPE_UINT64, NULL, 0 },
    { "geometry/v1/common.proto", "Color", "r", 1, FieldDescriptor::TYPE_UINT32, NULL, 0 },
    { "geometry/v1/common.proto", "Color", "g", 2, FieldDescriptor::TYPE_UINT32, NULL, 0 },
    { "geometry/v1/common.proto", "Color", "b", 3, FieldDescriptor::TYPE_UINT32, NULL, 0 },

    /* auth.proto */
    { "geometry/v1/auth.proto", "RegisterRequest", "username", 1, FieldDescriptor::TYPE_STRING, NULL, 0 },
    { "geometry/v1/auth.proto", "RegisterRequest", "password", 2, FieldDescriptor::TYPE_BYTES, NULL, 0 },
    { "geometry/v1/auth.proto", "RegisterResponse", "user_id", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.UserId", 0 },
    { "geometry/v1/auth.proto", "LoginRequest", "username", 1, FieldDescriptor::TYPE_STRING, NULL, 0 },
    { "geometry/v1/auth.proto", "LoginRequest", "password", 2, FieldDescriptor::TYPE_BYTES, NULL, 0 },
    { "geometry/v1/auth.proto", "LoginResponse", "token", 1, FieldDescriptor::TYPE_STRING, NULL, 0 },

    /* points.proto */
    { "geometry/v1/points.proto", "Coordinates", "x", 1, FieldDescriptor::TYPE_DOUBLE, NULL, 0 },
    { "geometry/v1/points.proto", "Coordinates", "y", 2, FieldDescriptor::TYPE_DOUBLE, NULL, 0 },
    { "geometry/v1/points.proto", "Coordinates", "z", 3, FieldDescriptor::TYPE_DOUBLE, NULL, 0 },
    { "geometry/v1/points.proto", "Point", "point_id", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.PointId", 0 },
    { "geometry/v1/points.proto", "Point", "coords", 2, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Coordinates", 0 },
    { "geometry/v1/points.proto", "CreatePointRequest", "coords", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Coordinates", 0 },
    { "geometry/v1/points.proto", "CreatePointResponse", "point", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Point", 0 },
    { "geometry/v1/points.proto", "MovePointRequest", "point_id", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.PointId", 0 },
    { "geometry/v1/points.proto", "MovePointRequest", "coords", 2, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Coordinates", 0 },
    { "geometry/v1/points.proto", "MovePointResponse", "point", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Point", 0 },
    { "geometry/v1/points.proto", "DeletePointRequest", "point_id", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.PointId", 0 },

    /* figures.proto */
    { "geometry/v1/figures.proto", "Face", "vertex_ids", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.PointId", 1 },
    { "geometry/v1/figures.proto", "Face", "color", 2, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Color", 0 },
    { "geometry/v1/figures.proto", "Figure", "figure_id", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.FigureId", 0 },
    { "geometry/v1/figures.proto", "Figure", "label", 2, FieldDescriptor::TYPE_STRING, NULL, 0 },
    { "geometry/v1/figures.proto", "Figure", "faces", 3, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Face", 1 },
    { "geometry/v1/figures.proto", "Figure", "color", 4, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Color", 0 },
    { "geometry/v1/figures.proto", "CreateFigureRequest", "label", 1, FieldDescriptor::TYPE_STRING, NULL, 0 },
    { "geometry/v1/figures.proto", "CreateFigureResponse", "figure", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Figure", 0 },
    { "geometry/v1/figures.proto", "AddFaceRequest", "figure_id", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.FigureId", 0 },
    { "geometry/v1/figures.proto", "AddFaceRequest", "face", 2, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Face", 0 },
    { "geometry/v1/figures.proto", "AddFaceResponse", "figure", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Figure", 0 },
    { "geometry/v1/figures.proto", "SetFigureColorRequest", "figure_id", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.FigureId", 0 },
    { "geometry/v1/figures.proto", "SetFigureColorRequest", "color", 2, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Color", 0 },
    { "geometry/v1/figures.proto", "SetFigureColorResponse", "figure", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Figure", 0 },
    { "geometry/v1/figures.proto", "SetFaceColorRequest", "figure_id", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.FigureId", 0 },
    { "geometry/v1/figures.proto", "SetFaceColorRequest", "face_index", 2, FieldDescriptor::TYPE_UINT32, NULL, 0 },
    { "geometry/v1/figures.proto", "SetFaceColorRequest", "color", 3, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Color", 0 },
    { "geometry/v1/figures.proto", "SetFaceColorResponse", "figure", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.Figure", 0 },

    /* geometry.proto */
    { "geometry/v1/geometry.proto", "ComputeAreaRequest", "figure_id", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.FigureId", 0 },
    { "geometry/v1/geometry.proto", "ComputeAreaResponse", "area", 1, FieldDescriptor::TYPE_DOUBLE, NULL, 0 },
    { "geometry/v1/geometry.proto", "ComputeVolumeRequest", "figure_id", 1, FieldDescriptor::TYPE_MESSAGE, "geometry.v1.FigureId", 0 },
    { "geometry/v1/geometry.proto", "ComputeVolumeResponse", "volume", 1, FieldDescriptor::TYPE_DOUBLE, NULL, 0 },
};

/* Ogni campo pinnato esiste, con lo stesso numero, lo stesso nome, lo stesso
 * tipo e la stessa cardinalità. Il doppio controllo (per nome e per numero)
 * scova sia la rinumerazione (FindFieldByName -> numero diverso) sia il riuso
 * di numero (FindFieldByNumber -> nome diverso). Con una mutazione del contratto
 * fallisce per asserzione (es. rinumerando `Coordinates.y` da 2 a 5:
 * "Expected 2 Was 5"). */
static void test_campi_stabili_nomi_e_numeri(void)
{
    size_t i;

    for (i = 0; i < sizeof(g_campi_pinnati) / sizeof(g_campi_pinnati[0]); ++i) {
        const campo_pinnato *p = &g_campi_pinnati[i];
        const FileDescriptor *fd = file_contratto(p->file);
        const Descriptor *d;
        const FieldDescriptor *f;
        const FieldDescriptor *by_number;

        TEST_ASSERT_NOT_NULL(fd);
        if (fd == NULL) {
            continue;
        }
        d = fd->FindMessageTypeByName(p->messaggio);
        TEST_ASSERT_NOT_NULL_MESSAGE(d, p->messaggio);
        if (d == NULL) {
            continue;
        }

        f = d->FindFieldByName(p->campo);
        TEST_ASSERT_NOT_NULL_MESSAGE(f, p->campo);
        if (f == NULL) {
            continue;
        }
        /* Il campo con quel NOME ha ancora quel NUMERO (niente rinumerazione). */
        TEST_ASSERT_EQUAL_INT_MESSAGE(p->numero, f->number(), p->campo);
        /* Il campo con quel NUMERO ha ancora quel NOME (niente riuso di numero). */
        by_number = d->FindFieldByNumber(p->numero);
        TEST_ASSERT_NOT_NULL(by_number);
        if (by_number == NULL) {
            continue;
        }
        TEST_ASSERT_TRUE_MESSAGE(by_number->name() == p->campo, p->campo);

        /* Tipo e cardinalità invariati: sono la superficie di compatibilità del
         * filo. Un cambio di tipo (es. double -> float) è un breaking change. */
        TEST_ASSERT_EQUAL_INT_MESSAGE((int)p->tipo, (int)f->type(), p->campo);
        TEST_ASSERT_EQUAL_INT_MESSAGE(p->ripetuto, f->is_repeated() ? 1 : 0, p->campo);
        if (p->tipo == FieldDescriptor::TYPE_MESSAGE) {
            TEST_ASSERT_NOT_NULL(f->message_type());
            TEST_ASSERT_TRUE_MESSAGE(
                f->message_type()->full_name() == p->tipo_messaggio, p->campo);
        }
    }
}

/* -------------------------------------------------------- servizi pinnati */

/* Snapshot della superficie dei servizi (E10/E01): per ogni RPC il tipo di
 * input e di output atteso. Pinnare (servizio, RPC, input, output) enforce
 * "aggiungere metodi RPC nuovi, non modificare le firme esistenti" (common.proto):
 * un rinomina della RPC, un cambio di request/response o uno streaming nuovo
 * falliscono qui. Le AGGIUNTE di RPC nuove NON falliscono. */
struct rpc_pinnata {
    const char *file;
    const char *servizio;
    const char *rpc;
    const char *input;  /* full name del tipo di request */
    const char *output; /* full name del tipo di response */
};

static const rpc_pinnata g_rpc_pinnate[] = {
    { "geometry/v1/auth.proto", "Auth", "Register",
      "geometry.v1.RegisterRequest", "geometry.v1.RegisterResponse" },
    { "geometry/v1/auth.proto", "Auth", "Login",
      "geometry.v1.LoginRequest", "geometry.v1.LoginResponse" },

    { "geometry/v1/points.proto", "Points", "CreatePoint",
      "geometry.v1.CreatePointRequest", "geometry.v1.CreatePointResponse" },
    { "geometry/v1/points.proto", "Points", "MovePoint",
      "geometry.v1.MovePointRequest", "geometry.v1.MovePointResponse" },
    { "geometry/v1/points.proto", "Points", "DeletePoint",
      "geometry.v1.DeletePointRequest", "geometry.v1.DeletePointResponse" },

    { "geometry/v1/figures.proto", "Figures", "CreateFigure",
      "geometry.v1.CreateFigureRequest", "geometry.v1.CreateFigureResponse" },
    { "geometry/v1/figures.proto", "Figures", "AddFace",
      "geometry.v1.AddFaceRequest", "geometry.v1.AddFaceResponse" },
    { "geometry/v1/figures.proto", "Figures", "SetFigureColor",
      "geometry.v1.SetFigureColorRequest", "geometry.v1.SetFigureColorResponse" },
    { "geometry/v1/figures.proto", "Figures", "SetFaceColor",
      "geometry.v1.SetFaceColorRequest", "geometry.v1.SetFaceColorResponse" },

    { "geometry/v1/geometry.proto", "Geometry", "ComputeArea",
      "geometry.v1.ComputeAreaRequest", "geometry.v1.ComputeAreaResponse" },
    { "geometry/v1/geometry.proto", "Geometry", "ComputeVolume",
      "geometry.v1.ComputeVolumeRequest", "geometry.v1.ComputeVolumeResponse" },
};

/* Ogni RPC pinnata esiste nel servizio atteso, con input/output invariati e
 * sempre unary (nessuno streaming: vincolo E10, "metodi esclusivamente gRPC
 * unary"). */
static void test_rpc_stabili_superficie_servizi(void)
{
    size_t i;

    for (i = 0; i < sizeof(g_rpc_pinnate) / sizeof(g_rpc_pinnate[0]); ++i) {
        const rpc_pinnata *p = &g_rpc_pinnate[i];
        const FileDescriptor *fd = file_contratto(p->file);
        const ServiceDescriptor *s;
        const MethodDescriptor *m;

        TEST_ASSERT_NOT_NULL(fd);
        if (fd == NULL) {
            continue;
        }
        s = fd->FindServiceByName(p->servizio);
        TEST_ASSERT_NOT_NULL_MESSAGE(s, p->servizio);
        if (s == NULL) {
            continue;
        }
        TEST_ASSERT_TRUE_MESSAGE(s->full_name() == std::string("geometry.v1.") + p->servizio,
            p->servizio);

        m = s->FindMethodByName(p->rpc);
        TEST_ASSERT_NOT_NULL_MESSAGE(m, p->rpc);
        if (m == NULL) {
            continue;
        }
        TEST_ASSERT_TRUE_MESSAGE(m->input_type()->full_name() == p->input, p->rpc);
        TEST_ASSERT_TRUE_MESSAGE(m->output_type()->full_name() == p->output, p->rpc);
        TEST_ASSERT_FALSE_MESSAGE(m->client_streaming(), p->rpc);
        TEST_ASSERT_FALSE_MESSAGE(m->server_streaming(), p->rpc);
    }
}

/* ------------------------------------------------- forward compatibility */

/* Un messaggio con un campo in più sconosciuto al client (server futuro che ha
 * aggiunto un campo con numero nuovo) si deserializza senza errore, conserva i
 * campi noti e preserva il campo sconosciuto. È il comportamento di default del
 * runtime proto3: un client v1 non si rompe se il server evolve il contratto in
 * modo additivo. */
static void test_forward_compat_campo_sconosciuto(void)
{
    geometry::v1::Point src;
    geometry::v1::Point dst;
    std::string bytes;

    src.mutable_point_id()->set_value(7);
    src.mutable_coords()->set_x(1.5);
    src.mutable_coords()->set_y(-2.5);
    src.mutable_coords()->set_z(3.0);

    /* Simula il server futuro: un campo aggiuntivo (numero 100, varint) che il
     * client v1 non conosce, aggiunto all'unknown set prima della serializzazione. */
    src.GetReflection()->MutableUnknownFields(&src)->AddVarint(100, 42);
    TEST_ASSERT_TRUE(src.SerializeToString(&bytes));

    /* Il client v1 deserializza: nessun errore, campi noti intatti, il campo
     * sconosciuto preservato (non scartato, non errore). */
    TEST_ASSERT_TRUE(dst.ParseFromString(bytes));
    TEST_ASSERT_EQUAL_UINT64(7, dst.point_id().value());
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 1.5, dst.coords().x());
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, -2.5, dst.coords().y());
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 3.0, dst.coords().z());
    TEST_ASSERT_EQUAL_INT(1, dst.GetReflection()->GetUnknownFields(dst).field_count());
}

/* Un messaggio serializzato dal client v1 si deserializza dal server senza
 * errore (backward compatibility) e i campi assenti nel messaggio assumono i
 * default di proto3. Qui: il server rilegge un Point v1. */
static void test_round_trip_client_v1(void)
{
    geometry::v1::Point src;
    geometry::v1::Point dst;
    std::string bytes;

    src.mutable_point_id()->set_value(42);
    src.mutable_coords()->set_x(0.0); /* default esplicito uguale all'assente */
    TEST_ASSERT_TRUE(src.SerializeToString(&bytes));
    TEST_ASSERT_TRUE(dst.ParseFromString(bytes));
    TEST_ASSERT_EQUAL_UINT64(42, dst.point_id().value());
    TEST_ASSERT_TRUE(dst.has_point_id());
    TEST_ASSERT_TRUE(dst.has_coords());
}

/* --------------------------------------------------------- default proto3 */

/* I campi mancanti assumono i default di proto3: numerici a 0, stringhe/bytes
 * vuoti, messaggi assenti, repeated vuoti. Un payload vuoto o parziale non è un
 * errore di deserializzazione: il contratto lo prevede (E02/E03 documentano la
 * distinzione "assente" vs "0.0" al confine, ma il runtime non fallisce). */
static void test_campi_mancanti_assumono_default(void)
{
    geometry::v1::Coordinates c;
    geometry::v1::Color color;
    geometry::v1::RegisterRequest req;
    geometry::v1::Face face;
    geometry::v1::ComputeAreaResponse area_resp;
    geometry::v1::Coordinates parziale;
    std::string bytes;

    /* Messaggi freschi: default proto3. */
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 0.0, c.x());
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 0.0, c.y());
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 0.0, c.z());
    TEST_ASSERT_EQUAL_INT(0, (int)color.r());
    TEST_ASSERT_EQUAL_INT(0, (int)color.g());
    TEST_ASSERT_EQUAL_INT(0, (int)color.b());
    TEST_ASSERT_EQUAL_STRING("", req.username().c_str());
    TEST_ASSERT_TRUE(req.password().empty());
    TEST_ASSERT_EQUAL_INT(0, face.vertex_ids_size());
    TEST_ASSERT_FALSE(face.has_color());
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 0.0, area_resp.area());

    /* Payload vuoto: deserializza senza errore, default invariati. */
    TEST_ASSERT_TRUE(c.ParseFromString(""));
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 0.0, c.z());

    /* Payload parziale (solo x): i campi mancanti restano al default. */
    parziale.set_x(3.0);
    TEST_ASSERT_TRUE(parziale.SerializeToString(&bytes));
    c.Clear();
    TEST_ASSERT_TRUE(c.ParseFromString(bytes));
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 3.0, c.x());
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 0.0, c.y());
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 0.0, c.z());
}

/* ------------------------------------------------------------- runner */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_package_geometry_v1_su_tutti_i_file);
    RUN_TEST(test_campi_stabili_nomi_e_numeri);
    RUN_TEST(test_rpc_stabili_superficie_servizi);
    RUN_TEST(test_forward_compat_campo_sconosciuto);
    RUN_TEST(test_round_trip_client_v1);
    RUN_TEST(test_campi_mancanti_assumono_default);
    return UNITY_END();
}
