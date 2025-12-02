#include "operaciones.h"
#include "bitmap.h"
#include <libgen.h>
#include "blocks_hash_index.h" // Agregar este include


// Las variables globales ya están declaradas como extern en operaciones.h

extern t_log *logger;
extern char *punto_montaje_global;
extern t_bitmap *bitmap_global;
extern int block_size_global;

bool bloque_fisico_tiene_otras_refs(const char* bloque_fisico_nombre, const char* file_actual, const char* tag_actual);
int borrar_directorio_recursivo(const char* dir_path);
static void free_char(char* ); 

int op_crear_file_tag(const char *file, const char *tag, int query_id)
{
    if (!file || !tag || query_id < 0)
    {
        log_error(logger, "##%d - CREATE: Parámetros inválidos", query_id);
        return -1;
    }

    char *ruta_file = string_from_format("%s/files/%s", punto_montaje_global, file);
    char *ruta_tag = string_from_format("%s/%s", ruta_file, tag);
    char *ruta_logical = string_from_format("%s/logical_blocks", ruta_tag);
    char *ruta_meta = string_from_format("%s/metadata.config", ruta_tag);

    if (mkdir(ruta_file, 0755) == -1 && errno != EEXIST)
    {
        log_error(logger, "##%d - CREATE: No se pudo crear el directorio File", query_id);
        free(ruta_file);
        free(ruta_tag);
        free(ruta_logical);
        free(ruta_meta);
        return -1;
    }

    if (mkdir(ruta_tag, 0755) == -1 && errno != EEXIST)
    {
        log_error(logger, "##%d - CREATE: No se pudo crear el directorio Tag", query_id);
        free(ruta_file);
        free(ruta_tag);
        free(ruta_logical);
        free(ruta_meta);
        return -1;
    }

    if (mkdir(ruta_logical, 0755) == -1 && errno != EEXIST)
    {
        log_error(logger, "##%d - CREATE: No se pudo crear el directorio logical_blocks", query_id);
        free(ruta_file);
        free(ruta_tag);
        free(ruta_logical);
        free(ruta_meta);
        return -1;
    }

    FILE *meta = fopen(ruta_meta, "w");
    if (!meta)
    {
        log_error(logger, "##%d - CREATE: No se pudo crear el archivo metadata", query_id);
        free(ruta_file);
        free(ruta_tag);
        free(ruta_logical);
        free(ruta_meta);
        return -1;
    }

    fprintf(meta, "TAMAÑO=0\nBLOCKS=[]\nESTADO=WORK_IN_PROGRESS\n");
    fclose(meta);

    //log_info(logger, "##%d - File Creado %s:%s", query_id, file, tag);

    free(ruta_file);
    free(ruta_tag);
    free(ruta_logical);
    free(ruta_meta);
    return 0;
}

/*bool bloque_fisico_tiene_otras_refs(const char *bloque_fisico_nombre, const char *file_actual, const char *tag_actual)
{
    char *ruta_files = string_from_format("%s/files", punto_montaje_global);
    DIR *dir_files = opendir(ruta_files);
    if (!dir_files)
    {
        free(ruta_files);
        return false;
    }

    struct dirent *entry_file;
    bool encontrado_otro = false;
    while ((entry_file = readdir(dir_files)) != NULL && !encontrado_otro)
    {
        if (strcmp(entry_file->d_name, ".") == 0 || strcmp(entry_file->d_name, "..") == 0)
            continue;

        char *nombre_file = entry_file->d_name;
        if (strcmp(nombre_file, file_actual) == 0)
            continue;

        char *ruta_file = string_from_format("%s/%s", ruta_files, nombre_file);
        DIR *dir_tags = opendir(ruta_file);
        if (!dir_tags)
        {
            free(ruta_file);
            continue;
        }

        struct dirent *entry_tag;
        while ((entry_tag = readdir(dir_tags)) != NULL && !encontrado_otro)
        {
            if (strcmp(entry_tag->d_name, ".") == 0 || strcmp(entry_tag->d_name, "..") == 0)
                continue;

            char *ruta_tag = string_from_format("%s/%s", ruta_file, entry_tag->d_name);
            char *ruta_logical_blocks = string_from_format("%s/logical_blocks", ruta_tag);

            DIR *dir_log_blocks = opendir(ruta_logical_blocks);
            if (dir_log_blocks)
            {
                struct dirent *entry_log_block;
                while ((entry_log_block = readdir(dir_log_blocks)) != NULL && !encontrado_otro)
                {
                    if (strcmp(entry_log_block->d_name, ".") == 0 || strcmp(entry_log_block->d_name, "..") == 0)
                        continue;

                    char *ruta_hard_link_interno = string_from_format("%s/%s", ruta_logical_blocks, entry_log_block->d_name);
                    struct stat stat_hard_link;
                    if (stat(ruta_hard_link_interno, &stat_hard_link) == 0)
                    {
                        char *nombre_bloque_real = basename(ruta_hard_link_interno);
                        char *nombre_bloque_real_copia = strdup(nombre_bloque_real);

                        if (nombre_bloque_real_copia && strcmp(nombre_bloque_real_copia, bloque_fisico_nombre) == 0)
                        {
                            encontrado_otro = true;
                            log_debug(logger, "Bloque %s encontrado en otro File:Tag: %s:%s", bloque_fisico_nombre, nombre_file, entry_tag->d_name);
                        }

                        if (nombre_bloque_real_copia)
                            free(nombre_bloque_real_copia);
                    }
                    free(ruta_hard_link_interno);
                }

                closedir(dir_log_blocks);
            }
            free(ruta_tag);
            free(ruta_logical_blocks);
        }

        closedir(dir_tags);
        free(ruta_file);
    }
    free(ruta_files);
    closedir(dir_files);
    return encontrado_otro;
}*/
//VERSION MEJORADA PARA QUE UTILICE ST_NLINK
bool bloque_fisico_tiene_otras_refs(const char *bloque_fisico_nombre, const char *file_actual, const char *tag_actual) {
    char *ruta_fisica = string_from_format("%s/physical_blocks/%s", punto_montaje_global, bloque_fisico_nombre);
    
    struct stat st;
    bool tiene_otras = false;
    
    if (stat(ruta_fisica, &st) == 0) {
        // st_nlink = número de hard links al archivo
        // 1 = solo en physical_blocks (nadie lo usa)
        // 2 = physical_blocks + 1 archivo lógico  
        // >2 = compartido por múltiples archivos lógicos
        if (st.st_nlink > 2) { 
            tiene_otras = true;
        }
    } else {
        log_error(logger, "Error haciendo stat al bloque %s: %s", bloque_fisico_nombre, strerror(errno));
    }
    
    free(ruta_fisica);
    return tiene_otras;
}

int op_truncar_file_tag(const char *file, const char *tag, uint32_t nuevo_tam, int query_id)
{   
    ////File/Tag Inexistente
    char* ruta_tag_dir = string_from_format("%s/files/%s/%s", punto_montaje_global, file, tag);
    if(access(ruta_tag_dir, F_OK) == -1) {
        log_error(logger, "##%d - OPERACIÓN: File:Tag %s:%s no existe", query_id, file, tag);
        free(ruta_tag_dir);
        return -1;
    }
    free(ruta_tag_dir);
    ////
    log_info(logger, "##%d - Iniciando TRUNCATE para %s:%s a tamaño %u", query_id, file, tag, nuevo_tam);

    if (!file || !tag || query_id < 0)
    {
        log_error(logger, "##%d - TRUNCATE: Parámetros inválidos", query_id);
        return -1;
    }

    /*char *ruta_tag_dir = string_from_format("%s/files/%s/%s", punto_montaje_global, file, tag);
    struct stat st;
    if (stat(ruta_tag_dir, &st) != 0)
    {
        log_error(logger, "##%d - TRUNCATE: File:Tag %s:%s no existe", query_id, file, tag);
        free(ruta_tag_dir);
        return -1;
    }
    free(ruta_tag_dir);*/

    char *ruta_meta = string_from_format("%s/files/%s/%s/metadata.config", punto_montaje_global, file, tag);
    t_config *metadata = config_create(ruta_meta);
    if (!metadata)
    {
        log_error(logger, "##%d - TRUNCATE: No se pudo leer metadata.config de %s:%s", query_id, file, tag);
        free(ruta_meta);
        return -1;
    }

    char *estado_str = config_get_string_value(metadata, "ESTADO");
    if (estado_str && strcmp(estado_str, "COMMITED") == 0)
    {
        log_error(logger, "##%d - Operación no permitida: File:Tag %s:%s está COMMITED", query_id, file, tag);
        config_destroy(metadata);
        //free(ruta_meta);
        return -1;
    }

    uint32_t tam_actual = config_get_int_value(metadata, "TAMAÑO");
    char *bloques_str = config_get_string_value(metadata, "BLOCKS");

    t_list *bloques_fisicos_actuales = list_create();
    if (bloques_str && strlen(bloques_str) > 2)
    {
        char *bloques_copia = strdup(bloques_str + 1);
        if (bloques_copia)
        {
            bloques_copia[strlen(bloques_copia) - 1] = '0';
            char **bloques_array = string_split(bloques_copia, ",");
            for (int i = 0; bloques_array[i] != NULL; i++)
            {
                int num_bloque = atoi(bloques_array[i]);
                list_add(bloques_fisicos_actuales, (void *)(intptr_t)num_bloque);
            }
            string_iterate_lines(bloques_array, (void *)free);
            free(bloques_array);
            free(bloques_copia);
        }
    }
    uint32_t bloques_actuales_necesarios = (tam_actual + block_size_global - 1) / block_size_global;
    uint32_t bloques_nuevos_necesarios = (nuevo_tam + block_size_global - 1) / block_size_global;

    char *ruta_logical_blocks_dir = string_from_format("%s/files/%s/%s/logical_blocks", punto_montaje_global, file, tag);
    int resultado = 0;

    if (bloques_nuevos_necesarios > bloques_actuales_necesarios)
    {
        log_info(logger, "##%d - TRUNCATE: Agregando %s:%s de %u bloques a %u bloques", query_id, file, tag, bloques_actuales_necesarios, bloques_nuevos_necesarios);

        for (int i = bloques_actuales_necesarios; i < bloques_nuevos_necesarios; i++) {
            // RESERVAR BLOQUE LIBRE - NO usar bloque 0
            /*int nuevo_bloque = bitmap_buscar_libre(bitmap_global);
            if (nuevo_bloque == -1) {
                log_error(logger, "##%d - Error: Espacio insuficiente en filesystem", query_id);
                return -1;
            }
            
            bitmap_ocupar(bitmap_global, nuevo_bloque);
            log_info(logger, "##%d - Bloque Físico Reservado - Número de Bloque: %d", query_id, nuevo_bloque);*/

            int nuevo_bloque = 0; // Siempre usar bloque 0 según enunciado
            // NO llamar bitmap_ocupar - el bloque 0 ya está ocupado desde la inicialización
    
            log_info(logger, "##%d - %s:%s Asignado bloque físico 0 (COW) para bloque lógico %d", 
                    query_id, file, tag, i);

            char *nombre_bloque_logico = string_from_format("%06d.dat", i);
            char *ruta_bloque_logico = string_from_format("%s/%s", ruta_logical_blocks_dir, nombre_bloque_logico);
            char *ruta_bloque_fisico = string_from_format("%s/physical_blocks/block%04d.dat", 
                                                         punto_montaje_global, nuevo_bloque);

            if (link(ruta_bloque_fisico, ruta_bloque_logico) == -1) {
                log_error(logger, "##%d - TRUNCATE: error creando hard link para bloque lógico %d - %s", 
                         query_id, i, strerror(errno));
                resultado = -1;
                free(nombre_bloque_logico);
                free(ruta_bloque_logico);
                free(ruta_bloque_fisico);
                break;
            }
            else {
                log_info(logger, "##%d - %s:%s Se agregó el hard link del bloque lógico %d al bloque físico %d", 
                        query_id, file, tag, i, nuevo_bloque);
            }
            list_add(bloques_fisicos_actuales, (void *)(intptr_t)nuevo_bloque);
            free(nombre_bloque_logico);
            free(ruta_bloque_logico);
            free(ruta_bloque_fisico);
        }
    
    }
    else if (bloques_nuevos_necesarios < bloques_actuales_necesarios)
    {
        log_info(logger, "##%d - TRUNCATE: Achicando%s:%s de %u bloques a %u bloques", query_id, file, tag, bloques_actuales_necesarios, bloques_nuevos_necesarios);
        for (int i = bloques_actuales_necesarios - 1; i >= (int)bloques_nuevos_necesarios; i--)
        {
            if (i < list_size(bloques_fisicos_actuales))
            {
                int bloque_fisico_a_liberar = (int)(intptr_t)list_get(bloques_fisicos_actuales, i);

                char *nombre_bloque_logico = string_from_format("%06d.dat", i);
                char *ruta_bloque_logico = string_from_format("%s/%s", ruta_logical_blocks_dir, nombre_bloque_logico);

                if (unlink(ruta_bloque_logico) == -1)
                {
                    log_error(logger, "##%d - TRUNCATE: Error eliminando hard link del bloque lógico %d de %s:%s - %s", query_id, i, file, tag, strerror(errno));
                }
                else
                {
                    log_info(logger, "##%d - %s:%s Se eliminóel hard link del bloque lógico %d al bloque físico %d", query_id, file, tag, i, bloque_fisico_a_liberar);
                }
                free(nombre_bloque_logico);
                free(ruta_bloque_logico);

                char *nombre_bloque_fisico = string_from_format("block%04d.dat", bloque_fisico_a_liberar);
                if (!bloque_fisico_tiene_otras_refs(nombre_bloque_fisico, file, tag))
                {
                    bitmap_liberar(bitmap_global, bloque_fisico_a_liberar);
                    log_info(logger, "##%d - Bloque Físico Liberado - Número de bloque: %d", query_id, bloque_fisico_a_liberar);
                }
                else
                {
                    log_debug(logger, "##%d - Bloque físico %d no se liberó porque tiene otras refs", query_id, bloque_fisico_a_liberar);
                }
                free(nombre_bloque_fisico);

                list_remove(bloques_fisicos_actuales, i);
            }
        }
    }

    if (resultado == 0)
    {
        t_list *bloques_actualizados = list_create();
        for (int i = 0; i < bloques_nuevos_necesarios; i++)
        {
            if (i < list_size(bloques_fisicos_actuales))
            {
                list_add(bloques_actualizados, list_get(bloques_fisicos_actuales, i));
            }
        }

        char *bloques_str_nueva = string_new();
        string_append(&bloques_str_nueva, "[");
        for (int i = 0; i < list_size(bloques_fisicos_actuales); i++)
        {
            if (i > 0)
                string_append(&bloques_str_nueva, ",");
            char *num_str = string_itoa((int)(intptr_t)list_get(bloques_fisicos_actuales, i));
            string_append(&bloques_str_nueva, num_str);
            free(num_str);
        }
        string_append(&bloques_str_nueva, "]");

        char* nuevo_tam_str = string_itoa(nuevo_tam);
        config_set_value(metadata, "TAMAÑO", nuevo_tam_str);
        free(nuevo_tam_str);
        config_set_value(metadata, "BLOCKS", bloques_str_nueva);

        if (!config_save(metadata))
        {
            log_error(logger, "##%d - TRUNCATE: Error al guardar metadata.config de %s:%s", query_id, file, tag);
            resultado = -1;
        }
        //else
        //{
        //    log_info(logger, "##%d - File Truncado %s:%s - Tamaño: %u", query_id, file, tag, nuevo_tam);
        //}
        free(bloques_str_nueva);
        list_destroy(bloques_actualizados);
    }

    config_destroy(metadata);
    list_destroy(bloques_fisicos_actuales);
    free(ruta_meta);
    free(ruta_logical_blocks_dir);

    return resultado;
}

int op_eliminar_tag(const char* file, const char* tag, int query_id){
    
    if(!file || !tag || query_id < 0){
        log_error(logger, "##%d - DELETE: Parámetros inválidos", query_id);
        return -1;
    }

    ////File/Tag Inexistente
    char* ruta_tag_dir = string_from_format("%s/files/%s/%s", punto_montaje_global, file, tag);
    if(access(ruta_tag_dir, F_OK) == -1) {
        log_error(logger, "##%d - OPERACIÓN: File:Tag %s:%s no existe", query_id, file, tag);
        free(ruta_tag_dir);
        return -1;
    }
    
    ////

    log_info(logger, "##%d - Iniciando Eliminación del Tag %s:%s", query_id, file, tag);
    

    /*char* ruta_tag_dir = string_from_format("%s/files/%s/%s", punto_montaje_global, file, tag);
    struct stat st;
    if (stat(ruta_tag_dir, &st) != 0){
        log_error(logger, "##%d - DELETE: File:Tag %s:%s no existe", query_id, file, tag);
        free(ruta_tag_dir);
        return -1;
    }*/

    char* ruta_meta = string_from_format("%s/metadata.config", ruta_tag_dir);
    t_config* metadata = config_create(ruta_meta);
    if(!metadata){
        log_error(logger, "##%d - DELETE: No se pudo leer metadata.config", query_id);
        free(ruta_meta);
        free(ruta_tag_dir);
        return -1;
    }

    char* bloques_str = config_get_string_value(metadata, "BLOCKS");
    t_list* bloques_fisicos_a_liberar = list_create();

    if(bloques_str && strlen(bloques_str) > 2){
        char* bloques_copia = strdup(bloques_str +1);
        if(bloques_copia){
            bloques_copia[strlen(bloques_copia) - 1] = '\0';
            char** bloques_array = string_split(bloques_copia, ",");
            for(int i =0; bloques_array[i] != NULL; i++){
                int num_bloque = atoi(bloques_array[i]);
                list_add(bloques_fisicos_a_liberar, (void*)(intptr_t)num_bloque);
            }
            string_iterate_lines(bloques_array, (void*)free);
            free(bloques_array);
            free(bloques_copia);
        }
    }

    bool error_duracion_proceso = false;
    for(int i =0; i < list_size(bloques_fisicos_a_liberar); i++){
        int bloque_fisico = (int)(intptr_t)list_get(bloques_fisicos_a_liberar,i);
        char* nombre_bloque_fisico = string_from_format("block%04d.dat", bloque_fisico);

        if(!bloque_fisico_tiene_otras_refs(nombre_bloque_fisico,file,tag)){
            bitmap_liberar(bitmap_global,bloque_fisico);
            log_info(logger, "##%d - Bloque Físico Liberado - Número de bloque: %d", query_id, bloque_fisico);
        }
        else {
            error_duracion_proceso = true;
            log_debug(logger, "##%d - Bloque Físico %d no se liberó porque tiene otras refs.", query_id, bloque_fisico);
        }
        free(nombre_bloque_fisico);
    }

    config_destroy(metadata);
    list_destroy(bloques_fisicos_a_liberar);
    free(ruta_meta);

    if(error_duracion_proceso){
        free(ruta_tag_dir);
        return -1;
    }

    int resultado_eliminacion = borrar_directorio_recursivo(ruta_tag_dir);
    if(resultado_eliminacion != 0){
        log_error(logger, "##%d - DELETE: Error al eliminar directorio de %s:%s - %s", query_id, file, tag, strerror(errno));
        free(ruta_tag_dir);
        return -1;
    }

    log_info(logger, "##%d- Tag Eliminado %s:%s", query_id, file, tag);
    free(ruta_tag_dir);
    
    return 0;
}

int borrar_directorio_recursivo(const char* dir_path){
    DIR* dir = opendir(dir_path);
    if(dir == NULL){
        return -1;
    }

    struct dirent* entry;
    int ret = 0;

    while(ret == 0){
        errno = 0;
        entry = readdir(dir);

        if(entry == NULL){
            if(errno != 0){
                log_error(logger, "Error al leer directorio '%s:%s'", dir_path, strerror(errno));
                ret = -1;
                break;
            }
            break;
        }

        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0){
            continue;
        }

        char* ruta_hijo = string_from_format("%s/%s", dir_path, entry->d_name);

        if(entry->d_type == DT_DIR){
            ret = borrar_directorio_recursivo(ruta_hijo);
            if(ret !=0){
                log_error(logger, "Error al borrar subdirectorio '%s", ruta_hijo);
            }
            free(ruta_hijo);  // ¡IMPORTANTE: LIBERAR MEMORIA!
        }
        else if(entry->d_type == DT_REG){
            ret = remove(ruta_hijo);
            if(ret != 0){
                log_error(logger, "Error eliminando archivo '%s'", ruta_hijo);
            }
            free(ruta_hijo);
        }
    }

    if (ret == 0) {
        closedir(dir);
        ret = rmdir(dir_path);
        if (ret != 0) {
             log_error(logger, "Error al eliminar directorio vacío '%s': %s", dir_path, strerror(errno));
        }
    } else {
        closedir(dir);
    }

    return ret;
}

////OPERACION ESCRIBIR///////////////
int obtener_bloque_fisico(t_config* metadata, uint32_t bloque_logico) {
    char* bloques_str = config_get_string_value(metadata, "BLOCKS");
    t_list* bloques = parsear_lista_bloques(bloques_str);

    if (bloque_logico >= list_size(bloques)) {
        list_destroy(bloques);
        return -1;  // no asignado
    }

    int bloque_fisico = (int)(intptr_t) list_get(bloques, bloque_logico);
    list_destroy(bloques);
    return bloque_fisico;
}

bool reemplazar_bloque_fisico(t_config* metadata, uint32_t logico, int nuevo_fisico) {
    char* bloques_str = config_get_string_value(metadata, "BLOCKS");
    t_list* bloques = parsear_lista_bloques(bloques_str);

    list_replace(bloques, logico, (void*)(intptr_t)nuevo_fisico);

    char* nuevos = serializar_lista_bloques(bloques);
    config_set_value(metadata, "BLOCKS", nuevos);
    config_save(metadata);

    free(nuevos);
    list_destroy(bloques);
    return true;
}

bool escribir_bloque_fisico(int bloque_fisico, void* contenido) {
    char* path = string_from_format("%s/physical_blocks/block%04d.dat",
                                    punto_montaje_global,
                                    bloque_fisico);

    FILE* f = fopen(path, "r+b");
    free(path);
    if(!f) return false;

    fseek(f, 0, SEEK_SET);
    fwrite(contenido, block_size_global, 1, f);
    fclose(f);
    return true;
}

bool bloque_fisico_es_unico(int bloque_fisico) {
    char* path_bloque = string_from_format(
        "%s/physical_blocks/block%04d.dat",
        punto_montaje_global,
        bloque_fisico
    );
    
    struct stat sb;
    if (stat(path_bloque, &sb) != 0) {
        free(path_bloque);
        return false; // No debería pasar si el bloque existe
    }
    
    free(path_bloque);

    // Si tiene 1 hard link → solo un File:Tag lo referencia
    return (sb.st_nlink == 1);
}

int op_escribir_bloque(const char* file, const char* tag, uint32_t bloque_logico, void* contenido, int query_id){
    
    char* ruta_meta = string_from_format("%s/files/%s/%s/metadata.config", punto_montaje_global, file, tag);
    t_config* metadata = config_create(ruta_meta);
    if (!metadata) {
        log_error(logger, "##%d - File:Tag %s:%s no existe", query_id, file, tag);
        free(ruta_meta);
        return -1;
    }

    char* estado = config_get_string_value(metadata, "ESTADO");
    if (estado && strcmp(estado, "COMMITED") == 0) {
        log_error(logger, "##%d - WRITE bloque no permitido, está COMMITED", query_id);
        config_destroy(metadata);
        free(ruta_meta);
        return -1;
    }

    int bloque_fisico_actual = obtener_bloque_fisico(metadata, bloque_logico);
    if (bloque_fisico_actual == -1) {
        log_error(logger, "##%d - WRITE: bloque lógico %u no asignado", query_id, bloque_logico);
        config_destroy(metadata);
        free(ruta_meta);
        return -1;
    }

    
    bool unico = bloque_fisico_es_unico(bloque_fisico_actual);
    int bloque_destino = bloque_fisico_actual;

    // 5. Copy-on-write si hay otras referencias
    if (!unico) {
        int nuevo = bitmap_buscar_libre(bitmap_global);
        if (nuevo == -1) {
            log_error(logger, "##%d - No hay bloques libres", query_id);
            config_destroy(metadata);
            free(ruta_meta);
            return -1;
        }

        bitmap_ocupar(bitmap_global, nuevo);
        reemplazar_bloque_fisico(metadata, bloque_logico, nuevo);

        bloque_destino = nuevo;

        //log_info(logger, "##%d - COW: bloque físico %d → %d", query_id, bloque_fisico_actual, nuevo);
    }

    // 6. Escribir el contenido en el bloque destino
    escribir_bloque_fisico(bloque_destino, contenido);

    config_destroy(metadata);
    free(ruta_meta);
    return 0;
}
/*int op_escribir_bloque(const char* file, const char* tag, uint32_t bloque_logico, void* contenido, int query_id) {

    char* ruta_tag_dir = string_from_format("%s/files/%s/%s", punto_montaje_global, file, tag);
    if(access(ruta_tag_dir, F_OK) == -1) {
        log_error(logger, "##%d - OPERACIÓN: File:Tag %s:%s no existe", query_id, file, tag);
        free(ruta_tag_dir);
        return -1;
    }
    free(ruta_tag_dir);

    // ESTA EN COMMIT?
    char* estado = config_get_string_value(metadata, "ESTADO");
    if(estado && strcmp(estado, "COMMITED") == 0) {
        log_error(logger, "##%d - Operación no permitida: File:Tag %s:%s está COMMITED", query_id, file, tag);
        config_destroy(metadata);
        //free(ruta_meta);
        return -1;
    }
    //BLOQUE LOGICO ASIGNADO?
    char* bloques_str = config_get_string_value(*metadata_out, "BLOCKS");
    *bloques_out = parsear_lista_bloques(bloques_str);

    if (bloque_logico >= list_size(*bloques_out)) {
        log_error(logger, "##%d - WRITE: Bloque lógico %u no asignado", query_id, bloque_logico);
        return false;
    }



    // 2. Obtener bloque físico actual
    char* bloques_str = config_get_string_value(metadata, "BLOCKS");
    t_list* bloques = parsear_lista_bloques(bloques_str);
    
    if(bloque_logico >= list_size(bloques)) {
        log_error(logger, "##%d - WRITE: Bloque lógico %u fuera de rango", query_id, bloque_logico);
        config_destroy(metadata);
        free(ruta_meta);
        list_destroy(bloques);
        return -1;
    }

    int bloque_fisico_actual = (int)(intptr_t)list_get(bloques, bloque_logico);

    // 3. Verificar referencias (copy-on-write)
    char* nombre_bloque_actual = string_from_format("block%04d.dat", bloque_fisico_actual);
    bool tiene_otras_refs = bloque_fisico_tiene_otras_refs(nombre_bloque_actual, file, tag);
    
    int bloque_fisico_a_escribir = bloque_fisico_actual;
    
    if(tiene_otras_refs) {
        // Copy-on-write: necesitamos nuevo bloque físico
        int nuevo_bloque = bitmap_buscar_libre(bitmap_global);
        
        if(nuevo_bloque == -1) {
            log_error(logger, "##%d - WRITE: No hay bloques libres", query_id);
            free(nombre_bloque_actual);
            config_destroy(metadata);
            free(ruta_meta);
            list_destroy(bloques);
            return -1;
        }
        
        bloque_fisico_a_escribir = nuevo_bloque;
        bitmap_ocupar(bitmap_global, nuevo_bloque);
        log_info(logger, "##%d - Bloque Físico Reservado - Número de Bloque: %d", query_id, nuevo_bloque);
        
        // Actualizar la lista de bloques
        list_replace(bloques, bloque_logico, (void*)(intptr_t)nuevo_bloque);
        
        // Actualizar metadata
        char* nuevos_bloques_str = serializar_lista_bloques(bloques);
        config_set_value(metadata, "BLOCKS", nuevos_bloques_str);
        config_save(metadata);
        free(nuevos_bloques_str);
    }

    // 4. Escribir contenido en el bloque físico
    char* ruta_bloque = string_from_format("%s/physical_blocks/block%04d.dat", punto_montaje_global, bloque_fisico_a_escribir);
    FILE* f = fopen(ruta_bloque, "wb");
    if(!f) {
        log_error(logger, "##%d - WRITE: Error abriendo bloque físico", query_id);
        free(ruta_bloque);
        free(nombre_bloque_actual);
        config_destroy(metadata);
        free(ruta_meta);
        list_destroy(bloques);
        return -1;
    }
    
    fwrite(contenido, 1, block_size_global, f);
    fclose(f);
    
    // Aplicar retardo por acceso a bloque
    int retardo_bloque = config_get_int_value(config, "RETARDO_ACCESO_BLOQUE");
    usleep(retardo_bloque * 1000);
    
    log_info(logger, "##%d - Bloque Lógico Escrito %s:%s - Número de Bloque: %u", query_id, file, tag, bloque_logico);
    
    free(ruta_bloque);
    free(nombre_bloque_actual);
    config_destroy(metadata);
    free(ruta_meta);
    list_destroy(bloques);
    return 0;
}*/

///////////////////////////////////////////////

///////////////
////
// En operaciones.c - VERSIÓN MEJORADA de op_commit_file_tag
int op_commit_file_tag(const char* file, const char* tag, int query_id) {
    if(!file || !tag || query_id < 0) {
        log_error(logger, "##%d - COMMIT: Parámetros inválidos", query_id);
        return -1;
    }

    ////File/Tag Inexistente
    char* ruta_tag_dir = string_from_format("%s/files/%s/%s", punto_montaje_global, file, tag);
    if(access(ruta_tag_dir, F_OK) == -1) {
        log_error(logger, "##%d - OPERACIÓN: File:Tag %s:%s no existe", query_id, file, tag);
        free(ruta_tag_dir);
        return -1;
    }
    free(ruta_tag_dir);
    ////

    // VERIFICACIÓN CRÍTICA MEJORADA - Inicializar si es NULL
    if (blocks_hash_index == NULL) {
        log_warning(logger, "##%d - COMMIT: blocks_hash_index es NULL - inicializando", query_id);
        blocks_hash_index = dictionary_create();
        if (blocks_hash_index == NULL) {
            log_error(logger, "##%d - COMMIT: No se pudo crear blocks_hash_index", query_id);
            return -1;
        }
    }

    if (bitmap_global == NULL) {
        log_error(logger, "##%d - COMMIT: bitmap_global es NULL", query_id);
        return -1;
    }

    // Verificar que el File:Tag existe
    /*char* ruta_tag_dir = string_from_format("%s/files/%s/%s", punto_montaje_global, file, tag);
    if(access(ruta_tag_dir, F_OK) == -1) {
        log_error(logger, "##%d - COMMIT: File:Tag %s:%s no existe", query_id, file, tag);
        free(ruta_tag_dir);
        return -1;
    }
    free(ruta_tag_dir);*/

    char* ruta_meta = string_from_format("%s/files/%s/%s/metadata.config", punto_montaje_global, file, tag);
    t_config* metadata = config_create(ruta_meta);
    if(!metadata) {
        log_error(logger, "##%d - COMMIT: No se pudo leer metadata de %s:%s", query_id, file, tag);
        free(ruta_meta);
        return -1;
    }

    // Verificar que no esté ya COMMITED
    char* estado = config_get_string_value(metadata, "ESTADO");
    if(estado && strcmp(estado, "COMMITED") == 0) {
        log_info(logger, "##%d - COMMIT: File:Tag %s:%s ya está confirmado", query_id, file, tag);
        config_destroy(metadata);
        free(ruta_meta);
        return 0;
    }

    // Obtener lista de bloques
    char* bloques_str = config_get_string_value(metadata, "BLOCKS");
    t_list* bloques = parsear_lista_bloques(bloques_str);

    bool hubo_cambios = false;
    int resultado = 0;

    // Procesar cada bloque para deduplicación
    for(int i = 0; i < list_size(bloques) && resultado == 0; i++) {
        int bloque_fisico_actual = (int)(intptr_t)list_get(bloques, i);
        
        // Verificar que el bloque físico existe
        if (!bitmap_esta_ocupado(bitmap_global, bloque_fisico_actual)) {
            log_error(logger, "##%d - COMMIT: Bloque físico %d no existe en bitmap", 
                     query_id, bloque_fisico_actual);
            resultado = -1;
            continue;
        }
        
        // Leer contenido del bloque físico
        char* ruta_bloque_actual = string_from_format("%s/physical_blocks/block%04d.dat", 
                                                     punto_montaje_global, bloque_fisico_actual);
        FILE* f = fopen(ruta_bloque_actual, "rb");
        if(!f) {
            log_error(logger, "##%d - COMMIT: Error abriendo bloque físico %d", 
                     query_id, bloque_fisico_actual);
            free(ruta_bloque_actual);
            resultado = -1;
            continue;
        }
        
        void* contenido = malloc(block_size_global);
        if (!contenido) {
            log_error(logger, "##%d - COMMIT: Error de memoria para bloque %d", 
                     query_id, bloque_fisico_actual);
            fclose(f);
            free(ruta_bloque_actual);
            resultado = -1;
            continue;
        }
        
        size_t leidos = fread(contenido, 1, block_size_global, f);
        fclose(f);
        
        if (leidos != block_size_global) {
            log_error(logger, "##%d - COMMIT: Lectura incompleta del bloque %d", 
                     query_id, bloque_fisico_actual);
            free(contenido);
            free(ruta_bloque_actual);
            resultado = -1;
            continue;
        }
        
        // Calcular hash MD5
        char* hash = hash_de_bloque(contenido, block_size_global);
        if (!hash) {
            log_error(logger, "##%d - COMMIT: Error calculando hash del bloque %d", 
                     query_id, bloque_fisico_actual);
            free(contenido);
            free(ruta_bloque_actual);
            resultado = -1;
            continue;
        }
        
        // Buscar bloque duplicado/
        char* bloque_existente = bloque_fisico_por_hash(blocks_hash_index, hash);

        if(bloque_existente != NULL) {
            // Extraer número del bloque existente
            int bloque_fisico_existente;
            if (sscanf(bloque_existente, "block%d", &bloque_fisico_existente) != 1) {
                log_error(logger, "##%d - COMMIT: Formato inválido en hash index: %s", 
                         query_id, bloque_existente);
                free(hash);
                free(bloque_existente);
                free(contenido);
                free(ruta_bloque_actual);
                resultado = -1;
                continue;
            }else {
                // Agregar nuevo hash al índice
                char* nombre_bloque = string_from_format("block%04d", bloque_fisico_actual);
                
                // ERROR ANTERIOR: pthread_mutex_lock(&mutex_hash_index); <-- BORRAR ESTA LINEA
                agregar_bloque_hash(blocks_hash_index, hash, nombre_bloque);
                // ERROR ANTERIOR: pthread_mutex_unlock(&mutex_hash_index); <-- BORRAR ESTA LINEA
                
                free(nombre_bloque);
            }
            
            // Si encontramos un bloque duplicado, reemplazar
            if(bloque_fisico_existente != bloque_fisico_actual) {
                resultado = reemplazar_bloque_por_duplicado(file, tag, i, 
                                                           bloque_fisico_actual, 
                                                           bloque_fisico_existente, 
                                                           bloques, query_id);
                if (resultado == 0) {
                    hubo_cambios = true;
                }
            }
            //free(bloque_existente);
        } else {
            // Agregar nuevo hash al índice
            char* nombre_bloque = string_from_format("block%04d", bloque_fisico_actual);
            pthread_mutex_lock(&mutex_hash_index);
            agregar_bloque_hash(blocks_hash_index, hash, nombre_bloque);
            pthread_mutex_unlock(&mutex_hash_index);
            free(nombre_bloque);
        }

        config_set_value(metadata, "ESTADO", "COMMITED");
        if (!config_save(metadata)) {
            log_error(logger,"ERROR EN EL CAMBIO DE ESTADO EN LA METADATA");
        } else {
            // Persistir índice de hash actualizado
            
            // ERROR ANTERIOR: pthread_mutex_lock(&mutex_hash_index); <-- BORRAR ESTA LINEA
            guardar_blocks_hash_index(punto_montaje_global, blocks_hash_index);
            // ERROR ANTERIOR: pthread_mutex_unlock(&mutex_hash_index); <-- BORRAR ESTA LINEA
            
            log_info(logger, "##%d - Commit de File:Tag %s:%s", query_id, file, tag);
        }
        
        free(contenido);
        free(hash);
        free(ruta_bloque_actual);
        
        // Aplicar retardo por acceso a bloque
        int retardo_bloque = config_get_int_value(config, "RETARDO_ACCESO_BLOQUE");
        if (retardo_bloque > 0) {
            usleep(retardo_bloque * 1000);
        }
    }

    // Actualizar metadata si no hubo errores
    if(resultado == 0) {
        if(hubo_cambios) {
            char* nuevos_bloques_str = serializar_lista_bloques(bloques);
            config_set_value(metadata, "BLOCKS", nuevos_bloques_str);
            config_save(metadata);
            free(nuevos_bloques_str);
        }
        
        config_set_value(metadata, "ESTADO", "COMMITED");
        if (!config_save(metadata)) {
            log_error(logger, "##%d - COMMIT: Error guardando metadata", query_id);
            resultado = -1;
        } else {
            // Persistir índice de hash actualizado
            pthread_mutex_lock(&mutex_hash_index);
            guardar_blocks_hash_index(punto_montaje_global, blocks_hash_index);
            pthread_mutex_unlock(&mutex_hash_index);
            log_info(logger, "##%d - Commit de File:Tag %s:%s", query_id, file, tag);
        }
    }
    
    config_destroy(metadata);
    free(ruta_meta);
    list_destroy(bloques);
    return resultado;
}

// Función auxiliar para manejar la deduplicación de bloques
int reemplazar_bloque_por_duplicado(const char* file, const char* tag, int bloque_logico,
                                   int bloque_actual, int bloque_existente, 
                                   t_list* bloques, int query_id) {
    
    char* ruta_logical_actual = string_from_format("%s/files/%s/%s/logical_blocks/%06d.dat", 
        punto_montaje_global, file, tag, bloque_logico);
    
    char* ruta_fisica_existente = string_from_format("%s/physical_blocks/block%04d.dat", 
        punto_montaje_global, bloque_existente);
    
    int resultado = 0;
    
    // Reemplazar hard link
    if (unlink(ruta_logical_actual) == -1) {
        log_error(logger, "##%d - COMMIT: Error eliminando hard link: %s", 
                 query_id, strerror(errno));
        resultado = -1;
    } else if (link(ruta_fisica_existente, ruta_logical_actual) == -1) {
        log_error(logger, "##%d - COMMIT: Error creando nuevo hard link: %s", 
                 query_id, strerror(errno));
        resultado = -1;
    } else {
        // Actualizar lista de bloques en memoria
        list_replace(bloques, bloque_logico, (void*)(intptr_t)bloque_existente);
        
        // Liberar bloque físico actual si no tiene otras referencias
        char* nombre_bloque_actual = string_from_format("block%04d.dat", bloque_actual);
        if(!bloque_fisico_tiene_otras_refs(nombre_bloque_actual, file, tag)) {
            bitmap_liberar(bitmap_global, bloque_actual);
            log_info(logger, "##%d - Bloque Físico Liberado - Número de Bloque: %d", 
                    query_id, bloque_actual);
        }
        
        log_info(logger, "##%d - %s:%s Deduplicación de Bloque - Bloque Lógico %d reasignado de %d a %d", 
                query_id, file, tag, bloque_logico, bloque_actual, bloque_existente);
        free(nombre_bloque_actual);
    }
    
    free(ruta_logical_actual);
    free(ruta_fisica_existente);
    
    return resultado;
}

///PARSEAR LISTA
bool es_lista_bloques_valida(const char* str) {
    if (!str) return false;
    int len = strlen(str);
    return len >= 2 && str[0] == '[' && str[len-1] == ']';
}

char* extraer_contenido(const char* str) {
    int len = strlen(str);
    return strndup(str + 1, len - 2);   // todo lo que está entre [ ... ]
}

t_list* parsear_lista_bloques(const char* bloques_str) {

    t_list* bloques = list_create();

    if (!es_lista_bloques_valida(bloques_str))
        return bloques;

    char* contenido = extraer_contenido(bloques_str);
    char** partes = string_split(contenido, ",");

    for (int i = 0; partes[i] != NULL; i++) {
        list_add(bloques, (void*)(intptr_t) atoi(partes[i]));
    }

    string_iterate_lines(partes, free_char);
    free(partes);
    free(contenido);

    return bloques;
}

static void free_char(char* s) {
    free(s);
}

///

// Función para serializar lista de bloques a string
char* serializar_lista_bloques(t_list* bloques) {
    char* resultado = string_new();
    string_append(&resultado, "[");
    
    for(int i = 0; i < list_size(bloques); i++) {
        if(i > 0) string_append(&resultado, ",");
        char* num_str = string_itoa((int)(intptr_t)list_get(bloques, i));
        string_append(&resultado, num_str);
        free(num_str);
    }
    
    string_append(&resultado, "]");
    return resultado;
}

///////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////
////////////////////OPERACION DE LECTURA MODIFICADA Y MEJORADA
///////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////
/*void* op_leer_bloque(const char* file, const char* tag, uint32_t bloque_logico, int query_id) {
    if(!file || !tag || query_id < 0) {
        log_error(logger, "##%d - READ: Parámetros inválidos", query_id);
        return NULL;
    }

    ////File/Tag Inexistente
    char* ruta_tag_dir = string_from_format("%s/files/%s/%s", punto_montaje_global, file, tag);
    if(access(ruta_tag_dir, F_OK) == -1) {
        log_error(logger, "##%d - OPERACIÓN: File:Tag %s:%s no existe", query_id, file, tag);
        free(ruta_tag_dir);
        return NULL;
    }
    
    ////


    // Validar que el File:Tag existe ANTES de intentar leer metadata
    //char* ruta_tag_dir = string_from_format("%s/files/%s/%s", punto_montaje_global, file, tag);
    //if(access(ruta_tag_dir, F_OK) == -1) {
    //    log_error(logger, "##%d - READ: File:Tag %s:%s no existe", query_id, file, tag);
    //    free(ruta_tag_dir);
    //    return NULL;
    //}
    //free(ruta_tag_dir);

    char* ruta_meta = string_from_format("%s/files/%s/%s/metadata.config", punto_montaje_global, file, tag);
    t_config* metadata = config_create(ruta_meta);
    if(!metadata) {
        log_error(logger, "##%d - READ: No se pudo leer metadata de %s:%s", query_id, file, tag);
        free(ruta_meta);
        return NULL;
    }

    // Obtener lista de bloques
    char* bloques_str = config_get_string_value(metadata, "BLOCKS");
    t_list* bloques = parsear_lista_bloques(bloques_str);
    
    // Validar rango del bloque lógico
    if(list_size(bloques) == 0) {
        log_error(logger, "##%d - READ: File:Tag %s:%s no tiene bloques asignados", query_id, file, tag);
        config_destroy(metadata);
        free(ruta_meta);
        list_destroy(bloques);
        return NULL;
    }

    if(bloque_logico >= list_size(bloques)) {
        log_error(logger, "##%d - READ: Bloque lógico %u fuera de rango. Máximo: %d", 
                 query_id, bloque_logico, list_size(bloques)-1);
        config_destroy(metadata);
        free(ruta_meta);
        list_destroy(bloques);
        return NULL;
    }

    int bloque_fisico = (int)(intptr_t)list_get(bloques, bloque_logico);
    
    // VERIFICAR que el bloque físico existe en el bitmap
    if (!bitmap_esta_ocupado(bitmap_global, bloque_fisico)) {
        log_error(logger, "##%d - READ: Bloque físico %d no está marcado como ocupado", 
                 query_id, bloque_fisico);
        config_destroy(metadata);
        free(ruta_meta);
        list_destroy(bloques);
        return NULL;
    }

    // Leer contenido del bloque físico
    char* ruta_bloque = string_from_format("%s/physical_blocks/block%04d.dat", 
                                         punto_montaje_global, bloque_fisico);
    
    // VERIFICAR que el archivo existe
    if (access(ruta_bloque, F_OK) == -1) {
        log_error(logger, "##%d - READ: Archivo de bloque físico no existe: %s", 
                 query_id, ruta_bloque);
        config_destroy(metadata);
        free(ruta_meta);
        free(ruta_bloque);
        list_destroy(bloques);
        return NULL;
    }

    FILE* f = fopen(ruta_bloque, "rb");
    if(!f) {
        log_error(logger, "##%d - READ: No se pudo abrir bloque físico %d - %s", 
                 query_id, bloque_fisico, strerror(errno));
        free(ruta_bloque);
        config_destroy(metadata);
        free(ruta_meta);
        list_destroy(bloques);
        return NULL;
    }
    
    void* contenido = malloc(block_size_global);
    if (!contenido) {
        log_error(logger, "##%d - READ: No se pudo alocar memoria para contenido", query_id);
        fclose(f);
        free(ruta_bloque);
        config_destroy(metadata);
        free(ruta_meta);
        list_destroy(bloques);
        return NULL;
    }

    // Leer el contenido completo
    size_t leidos = fread(contenido, 1, block_size_global, f);
    fclose(f);

    if (leidos != block_size_global) {
        log_error(logger, "##%d - READ: Lectura incompleta. Esperados: %d, Leídos: %zu", 
                 query_id, block_size_global, leidos);
        free(contenido);
        contenido = NULL;
    } 
    //else {log_info(logger, "##%d - Bloque Lógico Leído %s:%s - Número de Bloque: %u", query_id, file, tag, bloque_logico);}
    
    // Aplicar retardo por acceso a bloque
    int retardo_bloque = config_get_int_value(config, "RETARDO_ACCESO_BLOQUE"); 
    if (retardo_bloque > 0) {
        usleep(retardo_bloque * 1000);
    }
    
    free(ruta_bloque);
    config_destroy(metadata);
    free(ruta_meta);
    free(ruta_tag_dir);
    list_destroy(bloques);
    return contenido;
}*/
//verion mejorada de funcion lectura

static inline bool validar_inputs_lectura(const char* file, const char* tag) {
    return file && tag;
}


static inline bool validar_existencia_file_tag(const char* file, const char* tag) {
    char* ruta = string_from_format("%s/files/%s/%s", punto_montaje_global, file, tag);
    bool ok = (access(ruta, F_OK) == 0);
    free(ruta);
    return ok;
}

static inline bool validar_precondiciones_lectura(const char* file, const char* tag) {
    return validar_inputs_lectura(file, tag) && validar_existencia_file_tag(file, tag);
}


static t_config* abrir_metadata(const char* file, const char* tag) {
    char* ruta = string_from_format("%s/files/%s/%s/metadata.config", punto_montaje_global, file, tag);
    t_config* meta = config_create(ruta);
    free(ruta);
    return meta;
}

static inline int bloque_fisico_de_logico(t_config* meta, uint32_t logico) {
    char* bloques_str = config_get_string_value(meta, "BLOCKS");

    t_list* bloques = parsear_lista_bloques(bloques_str);

    if (!bloques || logico >= list_size(bloques)) {
        if (bloques) list_destroy(bloques);
        return -1;
    }

    int fisico = (int)(intptr_t) list_get(bloques, logico);
    list_destroy(bloques);

    return fisico;
}

static void* leer_bloque_fisico(int bloque_fisico) {

    char* path = string_from_format("%s/physical_blocks/block%04d.dat", punto_montaje_global, bloque_fisico);

    FILE* f = fopen(path, "rb");
    free(path);

    if (!f) return NULL;

    void* buffer = malloc(block_size_global);
    fread(buffer, 1, block_size_global, f);
    fclose(f);

    return buffer;
}

static inline bool bloque_fisico_invalido(int fisico) {
    return fisico < 0;
}

void* op_leer_bloque(const char* file, const char* tag, uint32_t bloque_logico, int query_id) {

    if (!validar_precondiciones_lectura(file, tag)) return NULL;

    t_config* meta = abrir_metadata(file, tag);
    if (!meta)
        return NULL;

    int fisico = bloque_fisico_de_logico(meta, bloque_logico);
    config_destroy(meta);

    if (bloque_fisico_invalido(fisico)) return NULL;

    return leer_bloque_fisico(fisico);
}

///////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////

// OPERACIÓN TAG - Crear nuevo Tag copiando desde origen
int op_crear_tag(const char* file_origen, const char* tag_origen, 
                 const char* file_destino, const char* tag_destino, int query_id) {
    
    if(!file_origen || !tag_origen || !file_destino || !tag_destino || query_id < 0) {
        log_error(logger, "##%d - TAG: Parámetros inválidos", query_id);
        return -1;
    }

    // Verificar que origen existe
    char* ruta_meta_origen = string_from_format("%s/files/%s/%s/metadata.config", 
                                               punto_montaje_global, file_origen, tag_origen);
    t_config* metadata_origen = config_create(ruta_meta_origen);
    if(!metadata_origen) {
        log_error(logger, "##%d - TAG: File:Tag origen %s:%s no existe", query_id, file_origen, tag_origen);
        free(ruta_meta_origen);
        return -1;
    }

    // Verificar que destino NO existe
    char* ruta_tag_destino = string_from_format("%s/files/%s/%s", 
                                               punto_montaje_global, file_destino, tag_destino);
    if(access(ruta_tag_destino, F_OK) == 0) {
        log_error(logger, "##%d - TAG: File:Tag destino %s:%s ya existe", query_id, file_destino, tag_destino);
        config_destroy(metadata_origen);
        free(ruta_meta_origen);
        free(ruta_tag_destino);
        return -1;
    }

    // Crear estructura de directorios destino
    char* ruta_file_destino = string_from_format("%s/files/%s", punto_montaje_global, file_destino);
    char* ruta_logical_destino = string_from_format("%s/logical_blocks", ruta_tag_destino);

    // Crear directorios (file puede existir, tag no)
    mkdir(ruta_file_destino, 0755);  // Si existe, no importa
    if(mkdir(ruta_tag_destino, 0755) == -1) {
        log_error(logger, "##%d - TAG: No se pudo crear directorio tag destino", query_id);
        goto error_cleanup;
    }
    if(mkdir(ruta_logical_destino, 0755) == -1) {
        log_error(logger, "##%d - TAG: No se pudo crear logical_blocks destino", query_id);
        goto error_cleanup;
    }

    // Copiar metadata con estado WORK_IN_PROGRESS
    char* ruta_meta_destino = string_from_format("%s/metadata.config", ruta_tag_destino);
    FILE* meta_dest = fopen(ruta_meta_destino, "w");
    if(!meta_dest) {
        log_error(logger, "##%d - TAG: No se pudo crear metadata destino", query_id);
        goto error_cleanup;
    }

    uint32_t tamanio = config_get_int_value(metadata_origen, "TAMAÑO");
    char* bloques_str = config_get_string_value(metadata_origen, "BLOCKS");
    
    fprintf(meta_dest, "TAMAÑO=%d\n", tamanio);
    fprintf(meta_dest, "BLOCKS=%s\n", bloques_str);
    fprintf(meta_dest, "ESTADO=WORK_IN_PROGRESS\n");
    fclose(meta_dest);

    // Copiar hard links de logical_blocks
    t_list* bloques = parsear_lista_bloques(bloques_str);
    for(int i = 0; i < list_size(bloques); i++) {
        char* nombre_bloque_logico = string_from_format("%06d.dat", i);
        char* ruta_bloque_logico_origen = string_from_format("%s/files/%s/%s/logical_blocks/%s", 
            punto_montaje_global, file_origen, tag_origen, nombre_bloque_logico);
        char* ruta_bloque_logico_destino = string_from_format("%s/%s", 
            ruta_logical_destino, nombre_bloque_logico);

        // Crear hard link al mismo bloque físico
        if(link(ruta_bloque_logico_origen, ruta_bloque_logico_destino) == -1) {
            log_error(logger, "##%d - TAG: Error creando hard link para bloque %d - %s", 
                     query_id, i, strerror(errno));
            free(nombre_bloque_logico);
            free(ruta_bloque_logico_origen);
            free(ruta_bloque_logico_destino);
            list_destroy(bloques);
            goto error_cleanup;
        }

        free(nombre_bloque_logico);
        free(ruta_bloque_logico_origen);
        free(ruta_bloque_logico_destino);
    }

    // Éxito - limpiar recursos
    list_destroy(bloques);
    config_destroy(metadata_origen);
    free(ruta_meta_origen);
    free(ruta_tag_destino);
    free(ruta_file_destino);
    free(ruta_logical_destino);
    free(ruta_meta_destino);

    //log_info(logger, "##%d - Tag creado %s:%s", query_id, file_destino, tag_destino);
    return 0;

error_cleanup:
    // Limpieza en caso de error
    config_destroy(metadata_origen);
    free(ruta_meta_origen);
    free(ruta_tag_destino);
    free(ruta_file_destino);
    free(ruta_logical_destino);
    free(ruta_meta_destino);
    return -1;
}