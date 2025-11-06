#include "physical_blocks.h"
#include <commons/log.h>

extern t_log* logger;

int physical_blocks_crear_todos(const char* punto_montaje, int fs_size, int block_size) {
    // Validacion de parametros
    if (block_size <= 0 || fs_size <= 0) {
        log_error(logger, "Parámetros inválidos para crear bloques físicos");
        return -1;
    }

    // calculo de bloques a crear en la ruta
    int total_blocks = fs_size / block_size;
    char ruta_physical[256];
    snprintf(ruta_physical, sizeof(ruta_physical), "%s/physical_blocks", punto_montaje);

    return 0;
}