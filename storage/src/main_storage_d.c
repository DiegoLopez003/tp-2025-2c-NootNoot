// main_storage_d.c
#include "main_storage_d.h"
#include "storage_conexiones.h"
#include "operaciones.h"
#include "physical_blocks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <pthread.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

// =======================
// VARIABLES GLOBALES
// =======================
// Definidas extern en main_storage_d.h para que otros módulos puedan usarlas.
t_dictionary *blocks_hash_index = NULL;
char *punto_montaje_global = NULL;
t_bitmap* bitmap_global = NULL;
int block_size_global = 0;

pthread_mutex_t mutex_bitmap;
pthread_mutex_t mutex_blocks_hash;

/* config, logger y config_superblock también se usan globalmente */
t_config* config = NULL;
t_log *logger = NULL;
t_config *config_superblock = NULL;

// mutex local para logs (solo en este archivo)
static pthread_mutex_t mutex_logs = PTHREAD_MUTEX_INITIALIZER;

// =======================
// PROTOTIPOS LOCALES
// =======================
static int enviar_respuesta_segura(int socket, int respuesta, int query_id);
static void limpiar_recursos(void);
static void sighandler(int signo);

static void crear_initial_file(const char *punto_montaje, int block_size);
static void iniciar_conexiones_worker(int socket_server);
static t_workerStorage* recibir_id_worker(int fd_cliente);
static t_workerStorage* recibir_paquete_id(int socket_worker);
static t_workerStorage* paquete_deserializar_s(t_buffer *buffer);
static void* atender_worker_storage(void *args);

/* Helpers utilizados dentro de atender_worker_storage */
static inline char* leer_string(void** stream);
static inline uint32_t leer_uint32(void** stream);
static inline void* copiar_contenido_bloque(void* stream, int query_id, int socket, int* respuesta_out);
static inline void enviar_y_loggear(int socket, int respuesta, int query_id, const char* op, const char* file, const char* tag);
static inline void procesar_lectura(int socket, void* stream, int query_id);

static inline void log_info_safe(const char* formato, ...) {
    va_list ap;
    char buffer[1024];

    pthread_mutex_lock(&mutex_logs);
    va_start(ap, formato);
    vsnprintf(buffer, sizeof(buffer), formato, ap);
    va_end(ap);
    log_info(logger, "%s", buffer);
    pthread_mutex_unlock(&mutex_logs);
}

static inline void log_error_safe(const char* formato, ...) {
    va_list ap;
    char buffer[1024];

    pthread_mutex_lock(&mutex_logs);
    va_start(ap, formato);
    vsnprintf(buffer, sizeof(buffer), formato, ap);
    va_end(ap);
    log_error(logger, "%s", buffer);
    pthread_mutex_unlock(&mutex_logs);
}

// =======================
// IMPLEMENTACIÓN
// =======================

/* Envía una respuesta (int) de forma segura al socket. */
static int enviar_respuesta_segura(int socket, int respuesta, int query_id) {
    int bytes_enviados = send(socket, &respuesta, sizeof(int), MSG_NOSIGNAL);
    if (bytes_enviados <= 0) {
        log_error(logger, "##%d - Error enviando respuesta al Worker: %s", query_id, strerror(errno));
        return -1;
    }
    return 0;
}

/* Libera recursos globales y destruye mutexes */
static void limpiar_recursos(void) {
    log_debug(logger, "Cerrando Storage y liberando recursos...");

    if (bitmap_global) {
        bitmap_destruir(bitmap_global);
        bitmap_global = NULL;
    }

    if (blocks_hash_index) {
        dictionary_destroy_and_destroy_elements(blocks_hash_index, free);
        blocks_hash_index = NULL;
    }

    if (punto_montaje_global) {
        free(punto_montaje_global);
        punto_montaje_global = NULL;
    }

    if (config) {
        config_destroy(config);
        config = NULL;
    }

    if (config_superblock) {
        config_destroy(config_superblock);
        config_superblock = NULL;
    }

    if (logger) {
        log_destroy(logger);
        logger = NULL;
    }

    /* destruir mutexes (si fueron inicializados) */
    pthread_mutex_destroy(&mutex_bitmap);
    pthread_mutex_destroy(&mutex_blocks_hash);
    pthread_mutex_destroy(&mutex_logs);
}

/* Manejo simple de señales (SIGINT) para terminar correctamente. */
static void sighandler(int signo) {
    if (signo == SIGINT) {
        log_info(logger, "Recibida señal de finalización (SIGINT). Cerrando...");
        limpiar_recursos();
        _exit(EXIT_SUCCESS);
    }
}

/* MAIN: inicialización, carga de config, init FS y bucle server */
int main(int argc, char *argv[])
{
    /* Inicialización preventiva */
    blocks_hash_index = NULL;
    punto_montaje_global = NULL;
    bitmap_global = NULL;
    block_size_global = 0;
    config = NULL;
    logger = NULL;

    pthread_mutex_init(&mutex_bitmap, NULL);
    pthread_mutex_init(&mutex_blocks_hash, NULL);
    pthread_mutex_init(&mutex_logs, NULL);

    if (argc < 2) {
        fprintf(stderr, "ERROR: Faltan argumentos.\nUso: %s <nombre_config>\n", argv[0]);
        return EXIT_FAILURE;
    }

    /* Logger */
    logger = log_create("logger_storage.log", "Storage", 1, LOG_LEVEL_INFO);
    if (!logger) {
        fprintf(stderr, "No se pudo crear logger\n");
        return EXIT_FAILURE;
    }

    log_info(logger, "---------------------------------------------");
    log_info(logger, "       INICIANDO MÓDULO STORAGE");
    log_info(logger, "---------------------------------------------");

    /* Señal para cierre ordenado */
    signal(SIGINT, sighandler);

    /* Cargar configuración (ruta absoluta + fallback relativo) */
    char *nombre_config = argv[1];
    char *ruta_config = string_from_format("/home/utnso/tp-2025-2c-NootNoot/storage/%s.config", nombre_config);
    config = config_create(ruta_config);
    if (config == NULL) {
        log_warning(logger, "No se encontró config en ruta absoluta. Probando ./config/...");
        free(ruta_config);
        ruta_config = string_from_format("./config/%s.config", nombre_config);
        config = config_create(ruta_config);
    }

    if (config == NULL) {
        log_error(logger, "¡ERROR FATAL! No se pudo abrir el archivo de configuración: %s", ruta_config);
        free(ruta_config);
        limpiar_recursos();
        return EXIT_FAILURE;
    }

    log_info(logger, "Configuración cargada desde: %s", ruta_config);
    free(ruta_config);

    /* Inicializar o restaurar FS (bitmap, blocks, etc.) */
    consulta_fresh();

    /* Iniciar servidor y comenzar a atender conexiones de workers */
    int puerto = config_get_int_value(config, "PUERTO_ESCUCHA");
    int server_fd = iniciar_servidor(puerto);
    if (server_fd == -1) {
        log_error(logger, "Error al iniciar el servidor en puerto %d", puerto);
        limpiar_recursos();
        return EXIT_FAILURE;
    }

    log_info(logger, "Servidor Storage LISTO en puerto %d", puerto);
    iniciar_conexiones_worker(server_fd);

    /* nunca llega acá mientras el servidor corra, pero por limpieza */
    limpiar_recursos();
    return EXIT_SUCCESS;
}

/* ----------------------------
   FUNCIONES AUXILIARES / SERVER
   ---------------------------- */

void iniciar_conexiones_worker(int socket_server)
{
    log_info(logger, "A la espera de clientes...");
    while (1) {
        int socket_cliente = esperar_cliente(socket_server);
        if (socket_cliente == -1) {
            log_error(logger, "Error aceptando cliente.");
            continue;
        }

        t_workerStorage *worker_recibido = recibir_id_worker(socket_cliente);
        if (!worker_recibido) {
            log_error(logger, "Handshake fallido. Cerrando conexión cliente.");
            close(socket_cliente);
            continue;
        }

        worker_recibido->socket_cliente = socket_cliente;
        log_info(logger, "Se recibió id_worker: %s (query_id=%d)", worker_recibido->id_worker, worker_recibido->query_id);

        pthread_t hilo_conexiones;
        if (pthread_create(&hilo_conexiones, NULL, atender_worker_storage, worker_recibido) != 0) {
            log_error(logger, "Error al crear hilo de atención a worker.");
            if (worker_recibido->id_worker) free(worker_recibido->id_worker);
            if (worker_recibido->modulo) free(worker_recibido->modulo);
            free(worker_recibido);
            close(socket_cliente);
            continue;
        }
        pthread_detach(hilo_conexiones);
    }
}

/* Recibe el paquete handshake y responde con BLOCK_SIZE + OK */
t_workerStorage *recibir_id_worker(int fd_cliente)
{
    t_workerStorage *paquete_worker = recibir_paquete_id(fd_cliente);
    if (paquete_worker == NULL) {
        log_error(logger, "Error al recibir handshake del WORKER");
        int result_error = -1;
        send(fd_cliente, &result_error, sizeof(int), 0);
        return NULL;
    }

    /* Leer superblock para obtener block_size y responder */
    char* ruta_super = string_from_format("%s/superblock.config", punto_montaje_global);
    config_superblock = config_create(ruta_super);
    free(ruta_super);

    if (!config_superblock) {
        log_error(logger, "No se pudo cargar superblock.config durante handshake");
        int result_error = -1;
        send(fd_cliente, &result_error, sizeof(int), 0);
        if (paquete_worker->id_worker) free(paquete_worker->id_worker);
        if (paquete_worker->modulo) free(paquete_worker->modulo);
        free(paquete_worker);
        return NULL;
    }

    char *super_block = config_get_string_value(config_superblock, "BLOCK_SIZE");
    int tam_super_block = super_block ? atoi(super_block) : block_size_global;
    int result_ok = 0;

    t_paquete *paquete = crear_paquete(HANDSHAKE_WORKER);
    agregar_a_paquete(paquete, &tam_super_block, sizeof(int));
    agregar_a_paquete(paquete, &result_ok, sizeof(int));
    enviar_paquete(paquete, fd_cliente);
    eliminar_paquete(paquete);

    return paquete_worker;
}

/* Recibe manualmente el paquete handshake (versión robusta) */
t_workerStorage* recibir_paquete_id(int socket_worker)
{
    int result_error = -1;
    t_paquete *paquete = malloc(sizeof(t_paquete));
    if (!paquete) return NULL;

    paquete->buffer = malloc(sizeof(t_buffer));
    if (!paquete->buffer) { free(paquete); return NULL; }

    if (recv(socket_worker, &(paquete->codigo_operacion), sizeof(int), MSG_WAITALL) <= 0) {
        free(paquete->buffer); free(paquete); return NULL;
    }
    if (recv(socket_worker, &(paquete->buffer->size), sizeof(uint32_t), MSG_WAITALL) <= 0) {
        free(paquete->buffer); free(paquete); return NULL;
    }

    paquete->buffer->stream = malloc(paquete->buffer->size);
    if (!paquete->buffer->stream) { free(paquete->buffer); free(paquete); return NULL; }

    if (recv(socket_worker, paquete->buffer->stream, paquete->buffer->size, MSG_WAITALL) <= 0) {
        free(paquete->buffer->stream); free(paquete->buffer); free(paquete); return NULL;
    }

    if (paquete->codigo_operacion != HANDSHAKE_WORKER) {
        log_error(logger, "Código de operación inválido en handshake");
        free(paquete->buffer->stream); free(paquete->buffer); free(paquete);
        send(socket_worker, &result_error, sizeof(int), 0);
        return NULL;
    }

    t_workerStorage *id_worker = paquete_deserializar_s(paquete->buffer);

    free(paquete->buffer->stream);
    free(paquete->buffer);
    free(paquete);
    return id_worker;
}

/* Deserializa el buffer recibido en estructura t_workerStorage */
t_workerStorage *paquete_deserializar_s(t_buffer *buffer)
{
    t_workerStorage *worker = malloc(sizeof(t_workerStorage));
    if (!worker) return NULL;

    void *stream = buffer->stream;

    memcpy(&(worker->len_modulo), stream, sizeof(int));
    stream += sizeof(int);

    worker->modulo = malloc(worker->len_modulo);
    memcpy(worker->modulo, stream, worker->len_modulo);
    stream += worker->len_modulo;

    memcpy(&(worker->len_id), stream, sizeof(int));
    stream += sizeof(int);

    worker->id_worker = malloc(worker->len_id);
    memcpy(worker->id_worker, stream, worker->len_id);
    stream += worker->len_id;

    memcpy(&(worker->query_id), stream, sizeof(int));

    return worker;
}

/* Hilo que atiende un Worker conectado (loop de recibir paquetes) */
void* atender_worker_storage(void *args)
{
    t_workerStorage *worker = (t_workerStorage *)args;
    int socket = worker->socket_cliente;
    int query_id = worker->query_id;

    log_info(logger, "##Se conecta el Worker %s", worker->id_worker);

    while (1) {
        t_paquete *paquete = recibir_paquete(socket);
        if (paquete == NULL) {
            log_info(logger, "##Se desconecta el Worker %s", worker->id_worker);
            break;
        }

        if (paquete->buffer == NULL || paquete->buffer->stream == NULL) {
            log_error(logger, "##%d - Paquete inválido recibido", query_id);
            int respuesta = -1;
            enviar_respuesta_segura(socket, respuesta, query_id);
            eliminar_paquete(paquete);
            continue;
        }

        int retardo_op = config_get_int_value(config, "RETARDO_OPERACION");
        usleep(1000 * retardo_op);

        void* stream = paquete->buffer->stream;
        int respuesta = 0;

        switch (paquete->codigo_operacion) {
            case OP_CREATE: {
                char* file = (char*)stream; stream += strlen(file) + 1;
                char* tag  = (char*)stream;
                respuesta = op_crear_file_tag(file, tag, query_id);
                if (respuesta == 0) log_info_safe("##%d - File Creado %s:%s", query_id, file, tag);
                else log_error_safe("##%d - Error creando File %s:%s", query_id, file, tag);
                enviar_respuesta_segura(socket, respuesta, query_id);
                break;
            }

            case OP_TRUNCATE: {
                char* file = (char*)stream; stream += strlen(file) + 1;
                char* tag  = (char*)stream; stream += strlen(tag) + 1;
                uint32_t nuevo_tamanio; memcpy(&nuevo_tamanio, stream, sizeof(uint32_t));
                respuesta = op_truncar_file_tag(file, tag, nuevo_tamanio, query_id);
                if (respuesta == 0) log_info_safe("##%d - File Truncado %s:%s - Tamaño: %u", query_id, file, tag, nuevo_tamanio);
                else log_error_safe("##%d - Error truncando File %s:%s", query_id, file, tag);
                enviar_respuesta_segura(socket, respuesta, query_id);
                break;
            }

            case OP_STORAGE_WRITE: {
                char* file = leer_string(&stream);
                char* tag  = leer_string(&stream);
                uint32_t b = leer_uint32(&stream);
                int resp_local = 0;
                void* contenido = copiar_contenido_bloque(stream, query_id, socket, &resp_local);
                if (!contenido) { respuesta = -1; break; }
                respuesta = op_escribir_bloque(file, tag, b, contenido, query_id);
                free(contenido);
                enviar_y_loggear(socket, respuesta, query_id, "WRITE", file, tag);
                break;
            }

            case OP_STORAGE_READ: {
                procesar_lectura(socket, stream, query_id);
                break;
            }

            case OP_STORAGE_COMMIT: {
                char* file = (char*)stream; stream += strlen(file) + 1;
                char* tag  = (char*)stream;
                respuesta = op_commit_file_tag(file, tag, query_id);
                if (respuesta == 0) log_info_safe("##%d - Commit de File:Tag %s:%s", query_id, file, tag);
                else log_error_safe("##%d - Error en commit de %s:%s", query_id, file, tag);
                enviar_respuesta_segura(socket, respuesta, query_id);
                break;
            }

            case OP_STORAGE_DELETE: {
                char* file = (char*)stream; stream += strlen(file) + 1;
                char* tag  = (char*)stream;
                respuesta = op_eliminar_tag(file, tag, query_id);
                if (respuesta == 0) log_info_safe("##%d - Tag Eliminado %s:%s", query_id, file, tag);
                else log_error_safe("##%d - Error eliminando tag %s:%s", query_id, file, tag);
                enviar_respuesta_segura(socket, respuesta, query_id);
                break;
            }

            case OP_STORAGE_TAG: {
                stream = paquete->buffer->stream;
                char* file_origen = (char*)stream; stream += strlen(file_origen)+1;
                char* tag_origen  = (char*)stream; stream += strlen(tag_origen)+1;
                char* file_dest    = (char*)stream; stream += strlen(file_dest)+1;
                char* tag_dest     = (char*)stream;
                respuesta = op_crear_tag(file_origen, tag_origen, file_dest, tag_dest, query_id);
                if (respuesta == 0) log_info_safe("##%d - Tag creado %s:%s", query_id, file_dest, tag_dest);
                else log_error_safe("##%d - Error creando tag %s:%s", query_id, file_dest, tag_dest);
                enviar_respuesta_segura(socket, respuesta, query_id);
                break;
            }

            case OP_STORAGE_FLUSH: {
                char* file = (char*)stream; stream += strlen(file) + 1;
                char* tag  = (char*)stream;
                log_info_safe("##%d - Solicitud de FLUSH para %s:%s", query_id, file, tag);
                respuesta = 0;
                enviar_respuesta_segura(socket, respuesta, query_id);
                break;
            }

            default: {
                log_warning(logger, "##%d - Operación Desconocida: %d", query_id, paquete->codigo_operacion);
                respuesta = -1;
                enviar_respuesta_segura(socket, respuesta, query_id);
                break;
            }
        }

        eliminar_paquete(paquete);
    }

    /* liberar memoria del worker (handshake) */
    if (worker->id_worker) free(worker->id_worker);
    if (worker->modulo) free(worker->modulo);
    free(worker);
    return NULL;
}

/* --------------------------
   HELPERS para lectura/escritura
   -------------------------- */

static inline char* leer_string(void** stream) {
    char* s = (char*)(*stream);
    *stream += strlen(s) + 1;
    return s;
}

static inline uint32_t leer_uint32(void** stream) {
    uint32_t v;
    memcpy(&v, *stream, sizeof(uint32_t));
    *stream += sizeof(uint32_t);
    return v;
}

static inline void* copiar_contenido_bloque(void* stream, int query_id, int socket, int* respuesta_out) {
    void* contenido = malloc(block_size_global);
    if (!contenido) {
        log_error(logger, "##%d - WRITE: No se pudo alocar memoria", query_id);
        *respuesta_out = -1;
        enviar_respuesta_segura(socket, *respuesta_out, query_id);
        return NULL;
    }
    memcpy(contenido, stream, block_size_global);
    return contenido;
}

static inline void enviar_y_loggear(int socket, int respuesta, int query_id, const char* op, const char* file, const char* tag) {
    enviar_respuesta_segura(socket, respuesta, query_id);
    if (respuesta == 0) log_info_safe("##%d - %s OK %s:%s", query_id, op, file, tag);
    else log_error_safe("##%d - %s ERROR %s:%s", query_id, op, file, tag);
}

static inline void enviar_paquete_read_ok(int socket, void* contenido) {
    t_paquete* paquete = crear_paquete(OP_STORAGE_READ);
    agregar_a_paquete(paquete, contenido, block_size_global);
    enviar_paquete(paquete, socket);
    eliminar_paquete(paquete);
}

static inline void enviar_paquete_read_error(int socket) {
    t_paquete* paquete = crear_paquete(OP_STORAGE_READ);
    paquete->buffer->size = 0;
    enviar_paquete(paquete, socket);
    eliminar_paquete(paquete);
}

static inline void procesar_lectura(int socket, void* stream, int query_id) {
    char* file = leer_string(&stream);
    char* tag  = leer_string(&stream);
    uint32_t bloque_logico;
    memcpy(&bloque_logico, stream, sizeof(uint32_t));

    void* contenido = op_leer_bloque(file, tag, bloque_logico, query_id);
    if (contenido) {
        enviar_paquete_read_ok(socket, contenido);
        free(contenido);
        log_info_safe("##%d - READ OK %s:%s (bloque %u)", query_id, file, tag, bloque_logico);
    } else {
        enviar_paquete_read_error(socket);
        log_error_safe("##%d - READ ERROR %s:%s (bloque %u)", query_id, file, tag, bloque_logico);
    }
}

/* --------------------------
   FUNCIONES AUXILIARES FS (CREAR INITIAL FILE)
   -------------------------- */

static void crear_initial_file(const char *punto_montaje, int block_size)
{
    char *ruta_file = string_from_format("%s/files/initial_file", punto_montaje);
    char *ruta_tag  = string_from_format("%s/files/initial_file/BASE", punto_montaje);
    char *ruta_logical = string_from_format("%s/files/initial_file/BASE/logical_blocks", punto_montaje);

    mkdir(ruta_file, 0755);
    mkdir(ruta_tag, 0755);
    mkdir(ruta_logical, 0755);

    char *ruta_meta = string_from_format("%s/files/initial_file/BASE/metadata.config", punto_montaje);
    FILE *meta = fopen(ruta_meta, "w");
    if (meta) {
        fprintf(meta, "TAMAÑO=%d\nBLOCKS=[0]\nESTADO=WORK_IN_PROGRESS\n", block_size);
        fclose(meta);
    }
    free(ruta_meta);

    char *ruta_hard = string_from_format("%s/files/initial_file/BASE/logical_blocks/000000.dat", punto_montaje);
    char *ruta_bloque_fisico = string_from_format("%s/physical_blocks/block0000.dat", punto_montaje);

    if (link(ruta_bloque_fisico, ruta_hard) == -1) {
        log_error(logger, "Falló hard link: %s", strerror(errno));
    }

    free(ruta_file);
    free(ruta_tag);
    free(ruta_logical);
    free(ruta_hard);
    free(ruta_bloque_fisico);
}
