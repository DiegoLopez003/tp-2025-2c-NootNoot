#include "worker_conexiones.h"
#include "conexiones_cliente.h"
#include "handshake.h"
#include "conexiones_cliente.h"
#include "conexiones_servidor.h"
#include "serializacion_envio.h"
#include <unistd.h>
#include <string.h>

int worker_conectar_master(ConfigWorker* cfg, const char* worker_id, t_log* logger) {
    int fd = crear_conexion_cliente_worker(cfg->ip_master, cfg->puerto_master, logger);
    if (fd < 0) {
        log_error(logger, "No se pudo conectar al Master %s:%d", cfg->ip_master, cfg->puerto_master);
        return -1;
    }
    log_info(logger, "Conectado al Master en %s:%d (fd=%d)", cfg->ip_master, cfg->puerto_master, fd);


    t_paquete* hs = crear_paquete_handshake("WORKER", worker_id);
    enviar_paquete(hs, fd);
    destruir_paquete(hs);

    return fd;
}

int worker_conectar_storage(ConfigWorker* cfg, const char* worker_id, t_log* logger, int* out_block_size) {
    int fd = crear_conexion_cliente_worker(cfg->ip_storage, cfg->puerto_storage, logger);
    if (fd < 0) {
        log_error(logger, "No se pudo conectar al Storage %s:%d", cfg->ip_storage, cfg->puerto_storage);
        return -1;
    }

    log_info(logger, "Conectado al Storage en %s:%d (fd=%d)", cfg->ip_storage, cfg->puerto_storage, fd);

    t_paquete* paquete = crear_paquete_handshake("WORKER", worker_id);
    enviar_paquete(paquete, fd);
    destruir_paquete(paquete);

    t_paquete* resp = recibir_paquete(fd);
    if (!resp) {
        log_error(logger, "Storage no respondió al handshake.");
        return -1;
    }

    if (resp->buffer->size < sizeof(int)) {
        log_error(logger, "Respuesta inválida del Storage (tamaño insuficiente).");
        destruir_paquete(resp);
        return -1;
    }

    int block_size = 0;
    int result_ok = 0;
    int offset = 0;

    memcpy(&block_size, resp->buffer->stream + offset, sizeof(int));
    offset += sizeof(int);

    if (resp->buffer->size >= offset + sizeof(int))
        memcpy(&result_ok, resp->buffer->stream + offset, sizeof(int));

    destruir_paquete(resp);

    if (block_size <= 0) {
        log_error(logger, "Storage envió un BLOCK_SIZE inválido (%d).", block_size);
        return -1;
    }

    if (out_block_size) *out_block_size = block_size;

    log_info(logger, "Handshake exitoso con Storage. Worker=%s | BLOCK_SIZE=%d", worker_id, block_size);
    return fd;
}

void* worker_escuchar_master(void* arg) {
    t_worker* w = (t_worker*)arg;
    log_info(w->logger, "Hilo de escucha al Master iniciado (fd=%d)", w->fd_master);

    while (1) {
        t_paquete* paquete = recibir_paquete(w->fd_master);
        log_info(w->logger, "Llego un paquete con codigo: %d", paquete->codigo_operacion);
        if (!paquete) {
            log_error(w->logger, "Conexión con el Master perdida. Cerrando hilo de escucha.");
            break;
        }

        switch (paquete->codigo_operacion) {
            case OP_EXEC_QUERY: {
                log_info(w->logger, "Recibiendo Query...");
                char* nombre_query = NULL; //Variable para el NOMBRE del archivo
                char* path_query_construido = NULL; //Variable para la ruta construida
                int start_pc = 0;

                void* stream = paquete->buffer->stream;
                int nombre_len = 0; //Variable para el tamaño del NOMBRE
                memcpy(&nombre_len, stream, sizeof(int)); //Recibe tamaño del NOMBRE
                stream += sizeof(int);

                // Deserializar NOMBRE
                nombre_query = malloc(nombre_len + 1); //Asigna memoria para NOMBRE
                memcpy(nombre_query, stream, nombre_len); //Copia NOMBRE
                nombre_query[nombre_len] = '\0';
                stream += nombre_len;

                // Deserializar start_pc
                memcpy(&start_pc, stream, sizeof(int));

                log_info(w->logger, "Master solicita ejecutar Query: %s desde PC=%d",
                nombre_query, start_pc); //Log con NOMBRE


                //Construir ruta completa
                path_query_construido = string_new();

                string_append(&path_query_construido, w->config->path_scripts); // Agregar path base
                if (path_query_construido[strlen(path_query_construido) - 1] != '/') { // Asegurar separador '/'
                    string_append(&path_query_construido, "/");
                }
                string_append(&path_query_construido, nombre_query); // Agregar nombre del archivo

                log_info(w->logger, "Ruta construida para Query: %s", path_query_construido);

                // Inicializar campos de desalojo antes de ejecutar
                pthread_mutex_lock(&w->mutex_desalojo);
                w->solicitud_desalojo_pendiente = false; // Restablecer flag antes de nueva ejecución
                w->pc_guardado_desalojo = -1;          // Restablecer PC guardado
                pthread_mutex_unlock(&w->mutex_desalojo);

                t_list* instrucciones = worker_instrucciones_cargar(path_query_construido, start_pc, w->logger); //Pasa RUTA_CONSTRUIDA
                if (instrucciones) {
                    worker_query_execute_all(w, instrucciones);
                    worker_instrucciones_destroy_list(instrucciones);
                } else {
                    log_error(w->logger, "Error al cargar las instrucciones del script: %s", path_query_construido); //Mensaje de error con RUTA_CONSTRUIDA
                }

                free(nombre_query); //Libera NOMBRE
                free(path_query_construido); //Libera RUTA_CONSTRUIDA
                break;
            }

            case OP_DESALOJO_QUERY: {
                log_info(w->logger, "Recibiendo solicitud de desalojo del Master...");
                // Indicar al bucle de ejecución que se debe detener
                pthread_mutex_lock(&w->mutex_desalojo);
                w->solicitud_desalojo_pendiente = true;
                pthread_mutex_unlock(&w->mutex_desalojo);

                // 2. Esperar un breve momento o usar condicionales si se implementa con semáforos/condvars.
                // En este ejemplo simple, asumimos que worker_query_execute_all
                // chequea el flag y se detiene rápidamente.
                // Si no se detiene inmediatamente, podrías necesitar un mecanismo de señalización más robusto.

                // 3. Enviar el PC guardado al Master
                // Importante: Esperar a que el PC se guarde efectivamente en w->pc_guardado_desalojo
                // antes de enviarlo. Esto podría requerir un condvar o un pequeño delay si no es inmediato.
                // Suponiendo que se guarda antes de que termine worker_query_execute_all:
                int pc_a_enviar = -1;
                pthread_mutex_lock(&w->mutex_desalojo);
                pc_a_enviar = w->pc_guardado_desalojo;
                pthread_mutex_unlock(&w->mutex_desalojo);

                t_paquete* respuesta_desalojo = crear_paquete(OP_RESPUESTA_DESALOJO);

                // Crear y llenar el buffer con el PC
                t_buffer* buffer_respuesta = buffer_create(sizeof(int)); // Tamaño para un int
                if (buffer_respuesta != NULL) {
                    buffer_add_int(buffer_respuesta, pc_a_enviar); // <-- Usar buffer_add_int

                    // Asociar el buffer al paquete
                    respuesta_desalojo->buffer = buffer_respuesta;

                    // Enviar el paquete
                    enviar_paquete(respuesta_desalojo, w->fd_master); // <-- enviar_paquete usa el socket
                    log_info(w->logger, "Enviando PC de desalojo al Master: %d", pc_a_enviar);
                } else {
                     log_error(w->logger, "Error al crear paquete de respuesta de desalojo.");
                }

                if (respuesta_desalojo != NULL) {
                    destruir_paquete(respuesta_desalojo);
                }
                break;
            }

            default:
                log_warning(w->logger, "Operación desconocida del Master: %d", paquete->codigo_operacion);
                break;
        }

        destruir_paquete(paquete);
    }

    return NULL;
}
