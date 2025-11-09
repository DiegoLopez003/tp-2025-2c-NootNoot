#include "operaciones.h"

void op_crear_file(char *file, char *tag)
{
    char path_file[100];
    sprintf(path_file, "/home/utnso/storage/files/%s", file);
    mkdir(path_file, 0755);

    char path_tag[150];
    sprintf(path_tag, "/home/utnso/storage/files/%s/%s", file, tag);
    mkdir(path_tag, 0755);

    char path_con_tag[200];
    sprintf(path_con_tag, "/home/utnso/storage/files/%s/%s/metadata.config", file, tag);

    FILE *f_metadata = fopen(path_con_tag, "w");
    if (f_metadata == NULL) {
        log_error(logger, "Error al crear metadata.config");
        return;
    }

    fprintf(f_metadata, "TAMANIO = 0\n");
    fprintf(f_metadata, "BLOQUES = []\n");
    fprintf(f_metadata, "ESTADO = WORK_IN_PROGRESS\n");

    fclose(f_metadata);
}

// Pseudo-código en el Storage al recibir WRITE
void manejar_write_bloque(char* file, char* tag, int bloque_logico, void* contenido, int block_size) {
    // 1. Calcular hash
    char* hash = hash_de_bloque(contenido, block_size);

    // 2. Buscar en el índice
    char* bloque_fisico_existente = bloque_fisico_por_hash(blocks_hash_index, hash);

    int num_bloque_fisico;
    if (bloque_fisico_existente) {
        // Reutilizar bloque físico
        sscanf(bloque_fisico_existente, "block%d", &num_bloque_fisico);
        log_info(logger, "Deduplicación: reusando bloque físico %d", num_bloque_fisico);
    } else {
        // Reservar nuevo bloque físico
        num_bloque_fisico = bitmap_buscar_libre(bitmap);
        bitmap_ocupar(bitmap, num_bloque_fisico);

        // Escribir en physical_blocks/blockXXXX.dat
        char* ruta_bloque = string_from_format("%s/physical_blocks/block%04d.dat", punto_montaje, num_bloque_fisico);
        FILE* f = fopen(ruta_bloque, "wb");
        fwrite(contenido, 1, block_size, f);
        fclose(f);
        free(ruta_bloque);

        // Registrar en el índice
        char* nombre_bloque = string_from_format("block%04d", num_bloque_fisico);
        agregar_bloque_hash(blocks_hash_index, hash, nombre_bloque);
        guardar_blocks_hash_index(punto_montaje, blocks_hash_index); // opcional: guardar después de N operaciones
        free(nombre_bloque);
    }

    // 3. Actualizar metadata.config del File:Tag (agregar/actualizar BLOCKS=[...])
    // 4. Crear hard link en logical_blocks/NNNNNN.dat → physical_blocks/blockXXXX.dat

    free(hash);
}