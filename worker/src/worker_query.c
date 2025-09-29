#include "worker_query.h"
#include <unistd.h>
#include <string.h>
#include <errno.h>

static void worker_mem_simulate_access(t_worker* worker, const char* dir, const t_instruccion* instr) {
    if (!worker || !worker->config) return;
    int retardo = worker->config->retardo_memoria;
    if (retardo > 0) usleep((useconds_t)retardo * 1000);

    log_info(worker->logger, "%s en memoria simulada (PC=%d) - %s:%s base=%u size=%u",
             dir, instr->pc,
             instr->file ?: "NULL",
             instr->tag ?: "NULL",
             instr->base, instr->size);
}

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
    switch (instr->tipo) {
        case INSTR_CREATE:
            log_info(worker->logger, "EXEC CREATE (PC=%d) - %s:%s", instr->pc, instr->file, instr->tag);
            rc = worker_storage_simulate_request(worker, "CREATE", instr);
            break;

        case INSTR_TRUNCATE:
            log_info(worker->logger, "EXEC TRUNCATE (PC=%d) - %s:%s size=%u",
                     instr->pc, instr->file, instr->tag, instr->size);
            rc = worker_storage_simulate_request(worker, "TRUNCATE", instr);
            break;

        case INSTR_WRITE:
            log_info(worker->logger, "EXEC WRITE (PC=%d) - %s:%s base=%u len=%zu",
                     instr->pc, instr->file, instr->tag, instr->base,
                     instr->contenido ? strlen(instr->contenido) : 0);
            worker_mem_simulate_access(worker, "WRITE", instr);
            break;

        case INSTR_READ:
            log_info(worker->logger, "EXEC READ (PC=%d) - %s:%s base=%u size=%u",
                     instr->pc, instr->file, instr->tag, instr->base, instr->size);
            worker_mem_simulate_access(worker, "READ", instr);
            break;

        case INSTR_TAG:
            log_info(worker->logger, "EXEC TAG (PC=%d) - %s:%s -> %s:%s",
                     instr->pc, instr->file, instr->tag, instr->file_dest, instr->tag_dest);
            rc = worker_storage_simulate_request(worker, "TAG", instr);
            break;

        case INSTR_COMMIT:
            log_info(worker->logger, "EXEC COMMIT (PC=%d) - %s:%s", instr->pc, instr->file, instr->tag);
            rc = worker_storage_simulate_request(worker, "COMMIT", instr);
            break;

        case INSTR_FLUSH:
            log_info(worker->logger, "EXEC FLUSH (PC=%d) - %s:%s", instr->pc, instr->file, instr->tag);
            rc = worker_storage_simulate_request(worker, "FLUSH", instr);
            break;

        case INSTR_DELETE:
            log_info(worker->logger, "EXEC DELETE (PC=%d) - %s:%s", instr->pc, instr->file, instr->tag);
            rc = worker_storage_simulate_request(worker, "DELETE", instr);
            break;

        case INSTR_END:
            log_info(worker->logger, "EXEC END (PC=%d) - Fin del script", instr->pc);
            break;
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