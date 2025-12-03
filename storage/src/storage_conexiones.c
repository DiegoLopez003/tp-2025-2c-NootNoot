#include "storage_conexiones.h"

// Variables globales externas necesarias
extern t_log* logger;
extern t_config* config;
extern int block_size_global; // Usado para el handshake y el buffer de lectura/escritura

// --- Prototipos de funciones privadas ---
static t_workerStorage *recibir_id_worker(int fd_cliente);
static t_workerStorage *recibir_paquete_id(int socket_worker);
static t_workerStorage *paquete_deserializar_s(t_buffer *buffer);
static void *atender_worker_storage(void *args);

// --- Implementación Pública ---

void iniciar_conexiones_worker(int socket_server) {
    log_info(logger, "Servidor Storage escuchando conexiones de Workers...");
    
    while (1) {
        int socket_cliente = esperar_cliente(socket_server);
        
        // Realizar Handshake
        t_workerStorage *worker = recibir_id_worker(socket_cliente);
        
        if (worker) {
            log_info(logger, "##Worker Conectado: %s (Socket: %d)", worker->id_worker, socket_cliente);
            
            pthread_t hilo;
            if (pthread_create(&hilo, NULL, atender_worker_storage, worker) != 0) {
                log_error(logger, "Error al crear hilo para Worker %s", worker->id_worker);
                close(socket_cliente);
                free(worker->id_worker);
                free(worker->modulo);
                free(worker);
            } else {
                pthread_detach(hilo);
            }
        } else {
            log_error(logger, "Falló el handshake con un cliente. Cerrando conexión.");
            close(socket_cliente);
        }
    }
}

// --- Implementaciones Privadas ---

static t_workerStorage *recibir_id_worker(int fd_cliente) {
    int result_ok = 0;
    int result_error = -1;
    
    // 1. Recibir identificación del Worker
    t_workerStorage *paquete_worker = recibir_paquete_id(fd_cliente);

    if (paquete_worker == NULL) {
        log_error(logger, "Error al recibir identificación del WORKER");
        send(fd_cliente, &result_error, sizeof(int), 0);
        return NULL;
    }

    paquete_worker->socket_cliente = fd_cliente;

    // 2. Responder con el tamaño de bloque (Handshake)
    // OPTIMIZACIÓN: Usamos la global en memoria en vez de leer config de disco
    int tam_block = block_size_global;

    t_paquete *paquete = crear_paquete(HANDSHAKE_WORKER);
    agregar_a_paquete(paquete, &tam_block, sizeof(int));
    agregar_a_paquete(paquete, &result_ok, sizeof(int));

    enviar_paquete(paquete, fd_cliente);
    eliminar_paquete(paquete);

    return paquete_worker;
}

static t_workerStorage *recibir_paquete_id(int socket_worker) {
    // Lógica de recepción manual para el handshake específico
    // Nota: Podría refactorizarse usando recibir_paquete de utils, pero respetamos la lógica original funcional
    t_paquete *paquete = malloc(sizeof(t_paquete));
    paquete->buffer = malloc(sizeof(t_buffer));
    int result_error = -1;

    if (recv(socket_worker, &(paquete->codigo_operacion), sizeof(int), 0) <= 0) {
        log_error(logger, "Error recibiendo op code en handshake");
        free(paquete->buffer); free(paquete);
        return NULL;
    }

    if (recv(socket_worker, &(paquete->buffer->size), sizeof(uint32_t), 0) <= 0) {
        log_error(logger, "Error recibiendo size en handshake");
        free(paquete->buffer); free(paquete);
        return NULL;
    }

    paquete->buffer->stream = malloc(paquete->buffer->size);
    if (recv(socket_worker, paquete->buffer->stream, paquete->buffer->size, 0) <= 0) {
        log_error(logger, "Error recibiendo stream en handshake");
        free(paquete->buffer->stream); free(paquete->buffer); free(paquete);
        return NULL;
    }

    if (paquete->codigo_operacion != HANDSHAKE_WORKER) {
        log_error(logger, "Código desconocido en handshake: %d", paquete->codigo_operacion);
        send(socket_worker, &result_error, sizeof(int), 0);
        eliminar_paquete(paquete); // Esto libera stream, buffer y paquete
        return NULL;
    }

    t_workerStorage *id_worker = paquete_deserializar_s(paquete->buffer);
    
    // Liberamos el paquete temporal (id_worker ya tiene copia de los datos necesarios)
    free(paquete->buffer->stream);
    free(paquete->buffer);
    free(paquete);

    return id_worker;
}

static t_workerStorage *paquete_deserializar_s(t_buffer *buffer) {
    t_workerStorage *worker = malloc(sizeof(t_workerStorage));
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

static void *atender_worker_storage(void *args) {
    t_workerStorage *worker = (t_workerStorage *)args;
    int socket = worker->socket_cliente;
    
    // Bucle principal de atención
    while (1) {
        t_paquete *paquete = recibir_paquete(socket);
        if (!paquete) {
            log_info(logger, "##Worker Desconectado: %s", worker->id_worker);
            break;
        }

        if (!paquete->buffer || !paquete->buffer->stream) {
            log_error(logger, "Paquete vacío o corrupto recibido de %s", worker->id_worker);
            eliminar_paquete(paquete);
            continue;
        }

        // Retardo simulado configurado
        int retardo_op = config_get_int_value(config, "RETARDO_OPERACION");
        usleep(1000 * retardo_op);

        void* stream = paquete->buffer->stream;
        int query_id;
        memcpy(&query_id, stream, sizeof(int));
        stream += sizeof(int);
        
        char* file = NULL;
        char* tag  = NULL;
        int respuesta = 0;

        switch (paquete->codigo_operacion) {
        case OP_CREATE:
            file = (char*)stream;
            stream += strlen(file) + 1;
            tag = (char*)stream;
            
            respuesta = op_crear_file_tag(file, tag, query_id);
            send(socket, &respuesta, sizeof(int), 0);
            break;

        case OP_TRUNCATE:
            file = (char*)stream;
            stream += strlen(file) + 1;
            tag = (char*)stream;
            stream += strlen(tag) + 1;
            
            uint32_t nuevo_tamanio;
            memcpy(&nuevo_tamanio, stream, sizeof(uint32_t));
            
            respuesta = op_truncar_file_tag(file, tag, nuevo_tamanio, query_id);
            send(socket, &respuesta, sizeof(int), 0);
            break;

        case OP_STORAGE_WRITE:
            file = (char*)stream;
            stream += strlen(file) + 1;
            tag = (char*)stream;
            stream += strlen(tag) + 1;
            
            uint32_t bloque_logico_w;
            memcpy(&bloque_logico_w, stream, sizeof(uint32_t));
            stream += sizeof(uint32_t);
            
            void* contenido = malloc(block_size_global);
            if (contenido) {
                memcpy(contenido, stream, block_size_global);
                respuesta = op_escribir_bloque(file, tag, bloque_logico_w, contenido, query_id);
                free(contenido);
            } else {
                log_error(logger, "Fallo malloc en WRITE");
                respuesta = -1;
            }
            
            send(socket, &respuesta, sizeof(int), 0);
            break;

        case OP_STORAGE_READ:
            file = (char*)stream;
            stream += strlen(file) + 1;
            tag = (char*)stream;
            stream += strlen(tag) + 1;
            
            uint32_t bloque_logico_r;
            memcpy(&bloque_logico_r, stream, sizeof(uint32_t));
            
            void* datos_leidos = op_leer_bloque(file, tag, bloque_logico_r, query_id);
            
            if (datos_leidos) {
                t_paquete* resp = crear_paquete(OP_STORAGE_READ);
                agregar_a_paquete(resp, datos_leidos, block_size_global);
                enviar_paquete(resp, socket);
                destruir_paquete(resp);
                free(datos_leidos);
            } else {
                void* paquete_error = malloc(sizeof(int) + sizeof(uint32_t));
                int offset = 0;
                
                // 1. Código de Operación (-1)
                int error_op = -1;
                memcpy(paquete_error + offset, &error_op, sizeof(int));
                offset += sizeof(int);
                
                // 2. Tamaño del Payload (0)
                uint32_t error_size = 0;
                memcpy(paquete_error + offset, &error_size, sizeof(uint32_t));
                offset += sizeof(uint32_t);
                
                // 3. ENVIAR TODO JUNTO (8 bytes)
                // Al ser un solo send, evitamos que el SO retenga el paquete parcial
                send(socket, paquete_error, offset, 0);
                
                free(paquete_error);

                log_error(logger, "##%d - READ: Falló. Paquete de error enviado (8 bytes).", query_id);
            }
            break;

        case OP_STORAGE_COMMIT:
            file = (char*)stream;
            stream += strlen(file) + 1;
            tag = (char*)stream;
            
            respuesta = op_commit_file_tag(file, tag, query_id);
            send(socket, &respuesta, sizeof(int), 0);
            break;

        case OP_STORAGE_DELETE:
            file = (char*)stream;
            stream += strlen(file) + 1;
            tag = (char*)stream;
            
            respuesta = op_eliminar_tag(file, tag, query_id);
            send(socket, &respuesta, sizeof(int), 0);
            break;

        case OP_STORAGE_TAG:
        {
            char* file_src = (char*)stream;
            stream += strlen(file_src) + 1;
            char* tag_src = (char*)stream;
            stream += strlen(tag_src) + 1;
            char* file_dst = (char*)stream;
            stream += strlen(file_dst) + 1;
            char* tag_dst = (char*)stream;
            
            respuesta = op_crear_tag(file_src, tag_src, file_dst, tag_dst, query_id);
            send(socket, &respuesta, sizeof(int), 0);
            break;
        }

        case OP_STORAGE_FLUSH:
            file = (char*)stream;
            stream += strlen(file) + 1;
            tag = (char*)stream;
            
            // Logueamos la operación para cumplir con el protocolo y debug
            log_info(logger, "##%d - Solicitud de FLUSH para %s:%s", query_id, file, tag);
            
            // las escrituras (WRITE) ya son directas al archivo (fopen/fwrite/fclose),
            // el FLUSH del lado del Storage es un "Checkpoint" o confirmación.
            // Respondemos OK para que el Worker pueda continuar.
            
            respuesta = 0;
            send(socket, &respuesta, sizeof(int), 0);
            break;
        
        default:
            log_warning(logger, "Operación desconocida recibida: %d", paquete->codigo_operacion);
            break;
        }

        eliminar_paquete(paquete);
    }

    // Limpieza al desconectar
    if(worker->id_worker) free(worker->id_worker);
    if(worker->modulo) free(worker->modulo);
    free(worker);
    
    return NULL;
}