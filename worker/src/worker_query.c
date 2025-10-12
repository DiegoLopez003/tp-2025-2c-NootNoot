#include "worker_query.h"
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>

#define MIN(a,b) ((a) < (b) ? (a) : (b))

/*static void worker_mem_simulate_access(t_worker* worker, const char* dir, const t_instruccion* instr) {
    if (!worker || !worker->config) return;
    int retardo = worker->config->retardo_memoria;
    if (retardo > 0) usleep((useconds_t)retardo * 1000);

    log_info(worker->logger, "%s en memoria simulada (PC=%d) - %s:%s base=%u size=%u",
             dir, instr->pc,
             instr->file ?: "NULL",
             instr->tag ?: "NULL",
             instr->base, instr->size);
}*/

static int worker_storage_simulate_request(t_worker* worker, const char* op, const t_instruccion* instr) {
    log_info(worker->logger, "[SIM] Storage: %s (PC=%d) - %s:%s",
             op, instr->pc,
             instr->file ?: "NULL",
             instr->tag ?: "NULL");
    return 0;
}


int worker_query_execute_instruction(t_worker* worker, t_instruccion* instr) {
    if (!worker || !instr) return -1;

    if (instr->tipo == INSTR_INVALID) {
        log_error(worker->logger, "Instrucción inválida en PC=%d — omitiendo", instr->pc);
        return -1;
    }

    int rc = 0;
    uint32_t block_size = worker->block_size;

    switch (instr->tipo) {
        case INSTR_CREATE:{
            pthread_mutex_lock(&worker->archivos_mutex);

            // Verificamos si ya existe
            t_archivo_worker* existente = worker_archivo_buscar(worker, instr->file, instr->tag);
            if (existente) {
                log_error(worker->logger,
                    "CREATE fallido: ya existe %s:%s", instr->file, instr->tag);
                pthread_mutex_unlock(&worker->archivos_mutex);
                return -1;
            }

            // Crear archivo local
            t_archivo_worker* nuevo = archivo_worker_create(instr->file, instr->tag);
            list_add(worker->archivos, nuevo);

            pthread_mutex_unlock(&worker->archivos_mutex);

            // Futuro: mandar request a Storage
            // storage_create(worker->fd_storage, instr->file, instr->tag);

            log_info(worker->logger,
                "## <QUERY_ID> - File Creado %s:%s", instr->file, instr->tag);
            break;
        }
        case INSTR_TRUNCATE:{
            int res = worker_archivo_truncar(worker, instr->file, instr->tag, instr->size);
            if (res == 0) {
                // Futuro: notificar al Storage
                // storage_truncate(worker->fd_storage, instr->file, instr->tag, instr->size);

                log_info(worker->logger,
                    "## <QUERY_ID> - File Truncado %s:%s - Nuevo tamaño: %u",
                    instr->file, instr->tag, instr->size);
            } else {
                log_error(worker->logger,
                    "TRUNCATE fallido: %s:%s (size=%u)", instr->file, instr->tag, instr->size);
                return -1;
            }
            break;
        }
        case INSTR_WRITE:{
            log_info(worker->logger, "EXEC WRITE (PC=%d) - %s:%s base=%u size=%u",
                    instr->pc, instr->file, instr->tag, instr->base, instr->size);

            // ⚠ Falta implementación real con memoria
            uint32_t remaining_w = instr->size;
            uint32_t cursor_w = 0;

            while (remaining_w > 0) {
                uint32_t offset_in_page = (instr->base + cursor_w) % worker->block_size;
                uint32_t can_write = MIN(worker->block_size - offset_in_page, remaining_w);

                // TODO: buscar frame en memoria, si no existe -> pedir a storage
                log_debug(worker->logger, "WRITE %u bytes en offset %u de %s:%s",
                        can_write, offset_in_page, instr->file, instr->tag);

                cursor_w += can_write;
                remaining_w -= can_write;
            }
            break;
        }
        case INSTR_READ:{
            log_info(worker->logger, "EXEC READ (PC=%d) - %s:%s base=%u size=%u",
                    instr->pc, instr->file, instr->tag, instr->base, instr->size);

            uint32_t remaining_r = instr->size;
            uint32_t cursor_r = 0;
            uint8_t* out_buffer = malloc(remaining_r);

            while (remaining_r > 0) {
                uint32_t offset_in_page = (instr->base + cursor_r) % worker->block_size;
                uint32_t can_read = MIN(worker->block_size - offset_in_page, remaining_r);

                // TODO: buscar frame y leer
                // void* data = memoria_read(...);

                log_debug(worker->logger, "READ %u bytes en offset %u de %s:%s",
                        can_read, offset_in_page, instr->file, instr->tag);

                cursor_r += can_read;
                remaining_r -= can_read;
            }

            free(out_buffer);
            break;
        }
        case INSTR_TAG:{
            log_info(worker->logger, "EXEC TAG (PC=%d) - %s:%s -> %s:%s",
                     instr->pc, instr->file, instr->tag, instr->file_destino, instr->tag_destino);
            rc = worker_storage_simulate_request(worker, "TAG", instr);
            break;
        }
        case INSTR_COMMIT:{
            log_info(worker->logger, "EXEC COMMIT (PC=%d) - %s:%s", instr->pc, instr->file, instr->tag);
            rc = worker_storage_simulate_request(worker, "COMMIT", instr);
            break;
        }
        case INSTR_FLUSH:{
            log_info(worker->logger, "EXEC FLUSH (PC=%d) - %s:%s", instr->pc, instr->file, instr->tag);
            rc = worker_storage_simulate_request(worker, "FLUSH", instr);
            break;
        }
        case INSTR_DELETE:{
            int res = worker_archivo_eliminar(worker, instr->file, instr->tag);
            if (res == 0) {
                // Futuro: notificar al Storage
                // storage_delete(worker->fd_storage, instr->file, instr->tag);

                log_info(worker->logger,
                    "## <QUERY_ID> - Tag Eliminado %s:%s", instr->file, instr->tag);
            } else {
                log_error(worker->logger,
                    "DELETE fallido: no existe %s:%s", instr->file, instr->tag);
                return -1;
            }
            break;
        }
        case INSTR_END:{
            log_info(worker->logger, "EXEC END (PC=%d) - Fin del script", instr->pc);
            break;
        }
        case INSTR_INVALID:{
            log_error(worker->logger, "Instrucción inválida en PC=%d", instr->pc);
            rc = -1;
            break;
        }
    }

    log_info(worker->logger, "INSTRUCCION_REALIZADA - PC=%d - %s",
             instr->pc, worker_instruccion_nombre_sin_param(instr));
    return rc;
}

int worker_query_execute_all(t_worker* worker, t_list* instrucciones) {
    if (!worker || !instrucciones) return -1;

    for (int i = 0; i < list_size(instrucciones); i++) {
        t_instruccion* instr = list_get(instrucciones, i);

        log_info(worker->logger, "FETCH - PC=%d - %s",
                 instr->pc, worker_instruccion_nombre_sin_param(instr));

        int rc = worker_query_execute_instruction(worker, instr);
        if (rc != 0)
            log_warning(worker->logger, "Error en PC=%d, continuando...", instr->pc);

        if (instr->tipo == INSTR_END) break;
    }
    return 0;
}