#include "physical_blocks.h"
#include <commons/log.h>

extern t_log* logger;

int physical_blocks_crear_todos(const char* punto_montaje, int fs_size, int block_size) {
    if (block_size <= 0 || fs_size <= 0) {
        log_error(logger, "Parámetros inválidos para crear bloques físicos");
        return -1;
    }

    return 0;
}