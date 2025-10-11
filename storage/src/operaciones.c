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