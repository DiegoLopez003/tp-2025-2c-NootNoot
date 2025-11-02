#include "worker_conexiones.h"
#include "conexiones_cliente.h"
#include "handshake.h"
#include "conexiones_cliente.h"
#include "conexiones_servidor.h"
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

    const char* modulo = "WORKER";
    int len_modulo = strlen(modulo) + 1;
    int len_id = strlen(worker_id) + 1;

    t_paquete* paquete = crear_paquete(HANDSHAKE);
    agregar_a_paquete(paquete, &len_modulo, sizeof(int));
    agregar_a_paquete(paquete, (void*)modulo, len_modulo);
    agregar_a_paquete(paquete, &len_id, sizeof(int));
    agregar_a_paquete(paquete, (void*)worker_id, len_id);
    enviar_paquete(paquete, fd);
    destruir_paquete(paquete);

    t_paquete* resp = recibir_paquete(fd);
    if (!resp || resp->buffer->size < (int)(sizeof(int) * 2)) {
        log_error(logger, "No se recibió handshake válido desde Storage.");
        destruir_paquete(resp);
        return -1;
    }

    int offset = 0;
    int block_size = 0;
    int result_ok = -1;

    memcpy(&block_size, resp->buffer->stream + offset, sizeof(int));
    offset += sizeof(int);
    memcpy(&result_ok, resp->buffer->stream + offset, sizeof(int));

    destruir_paquete(resp);

    if (result_ok != 0) {
        log_error(logger, "Storage rechazó el handshake con código de error %d.", result_ok);
        return -1;
    }

    if (block_size <= 0) {
        log_error(logger, "Storage envió un BLOCK_SIZE inválido (%d).", block_size);
        return -1;
    }

    if (out_block_size) *out_block_size = block_size;
    log_info(logger, "Handshake con Storage exitoso. BLOCK_SIZE = %d", block_size);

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
                //char* nombre_query = NULL; // <-- Cambio 1: Variable para el NOMBRE del archivo
                //char* path_query_construido = NULL; // <-- Cambio 1: Variable para la ruta construida
                char* scrip_path = NULL; //agregado rama bMaster-Refactor
                int start_pc = 0;

                void* stream = paquete->buffer->stream;
                int path_len = 0; //agregado rama bMaster-Refactor

                //int nombre_len = 0; // <-- Cambio 2: Variable para el tamaño del NOMBRE
                //memcpy(&nombre_len, stream, sizeof(int)); // <-- Cambio 2: Recibe tamaño del NOMBRE
                memcpy(&path_len, stream, sizeof(int)); //agregado rama bMaster-Refactor
                stream += sizeof(int);

                //nombre_query = malloc(nombre_len + 1); // <-- Cambio 2: Asigna memoria para NOMBRE
                //memcpy(nombre_query, stream, nombre_len); // <-- Cambio 2: Copia NOMBRE
                //nombre_query[nombre_len] = '\0';
                //stream += nombre_len;

                scrip_path = malloc(path_len + 1); //agregado rama bMaster-Refactor
                memcpy(scrip_path, stream, path_len); //agregado rama bMaster-Refactor
                scrip_path[path_len]= '\0'; //agregado rama bMaster-Refactor
                stream += sizeof(int); //agregado rama bMaster-Refactor

                memcpy(&start_pc, stream, sizeof(int));

                //log_info(w->logger, "Master solicita ejecutar Query: %s desde PC=%d",
                //nombre_query, start_pc); // <-- Cambio 3: Log con NOMBRE

                log_info(w->logger, "Master solicita ejecutar Query: %s desde PC=%d", scrip_path, start_pc); //agregado rama bMaster-Refactor

                /*
                // --- NUEVO: Construir la ruta completa ---
                // Asumiendo que w->cfg.path_queries contiene el path base desde la config
                path_query_construido = string_new(); // Asumiendo uso de commons/string.h
                string_append(&path_query_construido, w->cfg.path_queries); // Agregar path base
                if (path_query_construido[strlen(path_query_construido) - 1] != '/') { // Asegurar separador '/'
                    string_append(&path_query_construido, "/");
                }
                string_append(&path_query_construido, nombre_query); // Agregar nombre del archivo
                // --- FIN NUEVO ---

                log_info(w->logger, "Ruta construida para Query: %s", path_query_construido); // <-- Log informativo (opcional)
                */
                //t_list* instrucciones = worker_instrucciones_cargar(path_query_construido, start_pc, w->logger); // <-- Cambio 4: Pasa RUTA_CONSTRUIDA

                t_list* instrucciones = worker_instrucciones_cargar(scrip_path, start_pc, w->logger); //agregado rama bMaster-Refactor


                if (instrucciones) {
                    worker_query_execute_all(w, instrucciones);
                    worker_instrucciones_destroy_list(instrucciones);
                } else {
                    //log_error(w->logger, "Error al cargar las instrucciones del script: %s", path_query_construido); // <-- Cambio 5: Mensaje de error con RUTA_CONSTRUIDA
                    log_error(w->logger, "Error al cargar las instrucciones del script: %s", scrip_path); //agregado rama bMaster-Refactor
                }

                //free(nombre_query); // <-- Cambio 6: Libera NOMBRE
                //free(path_query_construido); // <-- Cambio 6: Libera RUTA_CONSTRUIDA
                free(scrip_path); 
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
