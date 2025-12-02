#include "operaciones.h"
#include "bitmap.h"
#include <libgen.h>
#include "blocks_hash_index.h"
#include <commons/collections/list.h>

// Variables globales externas
extern t_log *logger;
extern char *punto_montaje_global;
extern t_bitmap *bitmap_global;
extern int block_size_global;
extern t_config *config; // Necesario para consulta_fresh

// Prototipos locales de auxiliares
static void crear_initial_file(const char *punto_montaje, int block_size);
int borrar_directorio_recursivo(const char* dir_path); // Usado por op_eliminar_tag

// ADMINISTRACIÓN DEL FILESYSTEM

int evaluar_valor(char *valor_string) {
    if (strcmp(valor_string, "TRUE") == 0) return 1;
    if (strcmp(valor_string, "FALSE") == 0) return 2;
    return -1;
}

void borrar_contenido_directorio(char *path) {
    DIR *dir = opendir(path);
    struct dirent *entry;
    char filepath[512];

    if (dir == NULL) {
        log_error(logger, "No se pudo abrir el directorio para borrar contenido: %s", path);
        return;
    }
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        
        // No borramos el superblock si está ahí
        if (strcmp(entry->d_name, "superblock.config") == 0)
            continue;

        snprintf(filepath, sizeof(filepath), "%s/%s", path, entry->d_name);

        if (entry->d_type == DT_REG) {
            if(remove(filepath) == 0)
                log_trace(logger, "Eliminado archivo: %s", filepath);
            else
                log_error(logger, "Error eliminando: %s", filepath);
        } else if (entry->d_type == DT_DIR) {
            borrar_contenido_directorio(filepath);
            rmdir(filepath); // Borramos el directorio vacío
            log_trace(logger, "Eliminado directorio: %s", filepath);
        }
    }
    closedir(dir);
}

static void crear_initial_file(const char *punto_montaje, int block_size) {
    char *ruta_file = string_from_format("%s/files/initial_file", punto_montaje);
    char *ruta_tag = string_from_format("%s/files/initial_file/BASE", punto_montaje);
    char *ruta_logical = string_from_format("%s/files/initial_file/BASE/logical_blocks", punto_montaje);
    
    mkdir(ruta_file, 0755);
    mkdir(ruta_tag, 0755);
    mkdir(ruta_logical, 0755);

    // metadata.config
    char *ruta_meta = string_from_format("%s/files/initial_file/BASE/metadata.config", punto_montaje);
    FILE *meta = fopen(ruta_meta, "w");
    if (meta) {
        fprintf(meta, "TAMAÑO=%d\nBLOCKS=[0]\nESTADO=WORK_IN_PROGRESS\n", block_size);
        fclose(meta);
    }
    free(ruta_meta);

    // HARD LINK al bloque 0
    char *ruta_hard = string_from_format("%s/files/initial_file/BASE/logical_blocks/000000.dat", punto_montaje);
    char *ruta_bloque_fisico = string_from_format("%s/physical_blocks/block0000.dat", punto_montaje);

    if (link(ruta_bloque_fisico, ruta_hard) == -1) {
        log_error(logger, "Falló hard link initial_file: %s", strerror(errno));
    }

    free(ruta_file); free(ruta_tag); free(ruta_logical);
    free(ruta_hard); free(ruta_bloque_fisico);
}

void inicializar_fs_fresh(const char *punto_montaje) {
    // 1. Crear directorios base
    char *ruta_files = string_from_format("%s/files", punto_montaje);
    mkdir(ruta_files, 0755);
    free(ruta_files);
    
    char *ruta_pb = string_from_format("%s/physical_blocks", punto_montaje);
    mkdir(ruta_pb, 0755);
    free(ruta_pb);

    // 2. Superblock (Si no existe, se crea; si existe se lee para obtener datos)
    char *ruta_sb = string_from_format("%s/superblock.config", punto_montaje);
    FILE *f_sb = fopen(ruta_sb, "r");
    if (!f_sb) {
        f_sb = fopen(ruta_sb, "w");
        if(f_sb) {
            // Valores por defecto si no existe
            fprintf(f_sb, "FS_SIZE=4096\nBLOCK_SIZE=128\n");
            fclose(f_sb);
            log_info(logger, "Creado superblock.config por defecto.");
        }
    } else fclose(f_sb);

    t_config *superblock = config_create(ruta_sb);
    if(!superblock) {
        log_error(logger, "Error crítico: No se pudo cargar superblock.config");
        free(ruta_sb);
        return;
    }

    int fs_size = config_get_int_value(superblock, "FS_SIZE");
    int block_size = config_get_int_value(superblock, "BLOCK_SIZE");
    int total_blocks = fs_size / block_size;
    config_destroy(superblock);
    free(ruta_sb);

    // 3. Hash Index vacío
    char *ruta_hash = string_from_format("%s/blocks_hash_index.config", punto_montaje);
    FILE *f_hash = fopen(ruta_hash, "w");
    if (f_hash) fclose(f_hash);
    free(ruta_hash);
    
    // Reiniciamos el diccionario en memoria
    if(blocks_hash_index) dictionary_destroy_and_destroy_elements(blocks_hash_index, free);
    blocks_hash_index = dictionary_create();

    // 4. Bitmap y Bloques Físicos
    t_bitmap *bm = bitmap_crear(punto_montaje, total_blocks);
    if(bm) {
        bitmap_ocupar(bm, 0); // Bloque 0 reservado para initial_file
        
        // Actualizamos las globales
        bitmap_global = bm;   
        block_size_global = block_size;
    } else {
        log_error(logger, "Falló la creación del Bitmap en Fresh Start");
        return;
    }

    if (physical_blocks_crear_todos(punto_montaje, fs_size, block_size) != 0) {
        log_error(logger, "Error creando bloques físicos");
        return;
    }

    // 5. Initial File
    crear_initial_file(punto_montaje, block_size);
    log_info(logger, "FileSystem inicializado correctamente (FRESH START).");
}

void consulta_fresh() {
    char *punto_montaje = config_get_string_value(config, "PUNTO_MONTAJE");
    // Actualizamos la global si no estaba seteada
    if(punto_montaje_global) free(punto_montaje_global);
    punto_montaje_global = strdup(punto_montaje);

    char *fresh_str = config_get_string_value(config, "FRESH_START");
    int fresh = evaluar_valor(fresh_str);

    if (fresh == 1) { // TRUE
        log_info(logger, "---------------------------------------------");
        log_info(logger, "FRESH_START = TRUE. Inicializando FS limpio...");
        log_info(logger, "---------------------------------------------");
        borrar_contenido_directorio(punto_montaje);
        inicializar_fs_fresh(punto_montaje);
    } 
    else if (fresh == 2) { // FALSE
        log_info(logger, "---------------------------------------------");
        log_info(logger, "FRESH_START = FALSE. Levantando FS existente...");
        log_info(logger, "---------------------------------------------");
        
        // Cargar índice desde archivo
        if(blocks_hash_index) dictionary_destroy_and_destroy_elements(blocks_hash_index, free);
        blocks_hash_index = cargar_blocks_hash_index(punto_montaje);
        if(!blocks_hash_index) {
            log_warning(logger, "No se pudo cargar índice hash, creando uno vacío.");
            blocks_hash_index = dictionary_create();
        }

        // Cargar config para saber tamaño de bloque y crear bitmap
        char *ruta_sb = string_from_format("%s/superblock.config", punto_montaje);
        t_config *sb = config_create(ruta_sb);
        if(!sb) {
             log_error(logger, "No se encuentra superblock.config para iniciar FS existente.");
             free(ruta_sb);
             return;
        }

        int fs_size = config_get_int_value(sb, "FS_SIZE");
        int block_size = config_get_int_value(sb, "BLOCK_SIZE");
        int total_blocks = fs_size / block_size;
        
        block_size_global = block_size;
        config_destroy(sb);
        free(ruta_sb);

        // Cargar bitmap existente
        bitmap_global = bitmap_crear(punto_montaje, total_blocks);
    } else {
        log_error(logger, "Valor de FRESH_START inválido en config. Use TRUE o FALSE.");
    }
}

// OPERACIONES DEL WORKER

int op_crear_file_tag(const char *file, const char *tag, int query_id)
{
    if (!file || !tag || query_id < 0)
    {
        log_error(logger, "##%d - CREATE: Parámetros inválidos", query_id);
        return -1;
    }

    // Mutex para proteger la operación de creación completa
    pthread_mutex_lock(&mutex_file_operations);

    char *ruta_file = string_from_format("%s/files/%s", punto_montaje_global, file);
    char *ruta_tag = string_from_format("%s/%s", ruta_file, tag);
    char *ruta_logical = string_from_format("%s/logical_blocks", ruta_tag);
    char *ruta_meta = string_from_format("%s/metadata.config", ruta_tag);

    if (mkdir(ruta_file, 0755) == -1 && errno != EEXIST)
    {
        log_error(logger, "##%d - CREATE: No se pudo crear el directorio File", query_id);
        // Liberar recursos antes de retornar
        free(ruta_file); free(ruta_tag); free(ruta_logical); free(ruta_meta);
        // Liberar el mutex antes de retornar
        pthread_mutex_unlock(&mutex_file_operations);
        return -1;
    }

    if (mkdir(ruta_tag, 0755) == -1 && errno != EEXIST)
    {
        log_error(logger, "##%d - CREATE: No se pudo crear el directorio Tag", query_id);
        free(ruta_file); free(ruta_tag); free(ruta_logical); free(ruta_meta);
        pthread_mutex_unlock(&mutex_file_operations);
        return -1;
    }

    if (mkdir(ruta_logical, 0755) == -1 && errno != EEXIST)
    {
        log_error(logger, "##%d - CREATE: No se pudo crear el directorio logical_blocks", query_id);
        free(ruta_file); free(ruta_tag); free(ruta_logical); free(ruta_meta);
        pthread_mutex_unlock(&mutex_file_operations);
        return -1;
    }

    FILE *meta = fopen(ruta_meta, "w");
    if (!meta)
    {
        log_error(logger, "##%d - CREATE: No se pudo crear el archivo metadata", query_id);
        free(ruta_file); free(ruta_tag); free(ruta_logical); free(ruta_meta);
        pthread_mutex_unlock(&mutex_file_operations);
        return -1;
    }

    fprintf(meta, "TAMAÑO=0\nBLOCKS=[]\nESTADO=WORK_IN_PROGRESS\n");
    fclose(meta);

    log_info(logger, "##%d File Creado %s:%s", query_id, file, tag);

    free(ruta_file);
    free(ruta_tag);
    free(ruta_logical);
    free(ruta_meta);

    // Liberar el mutex al finalizar la operación
    pthread_mutex_unlock(&mutex_file_operations);
    return 0;
}

bool bloque_fisico_tiene_otras_refs(const char *bloque_fisico_nombre, const char *file_actual, const char *tag_actual)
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
        
        // Si es el mismo archivo que estamos procesando, necesitamos entrar para ver si hay OTROS tags
        // Si es otro archivo, seguro cuenta como referencia externa.
        bool es_mismo_file = (strcmp(nombre_file, file_actual) == 0);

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
            
            // Si es el mismo File y el mismo Tag, no cuenta como "otra referencia"
            if (es_mismo_file && strcmp(entry_tag->d_name, tag_actual) == 0)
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
                    
                    // Verificamos a dónde apunta el enlace
                    // Un enfoque más rápido sería leer el inodo, pero usaremos nombre por consistencia con la lógica
                    // La lógica usa basename para comparar el nombre del target. 
                    // OJO: 'link' crea un hard link. Si comparamos nombres de archivo destino... 
                    // En realidad, para saber si es el MISMO bloque físico, deberíamos comparar inodos con stat.
                    // Pero la implementación original compara el nombre real del archivo.
                    
                    // simplificar lógica original que parecía funcionar:
                    // Asumo que el hardlink apunta al bloque físico tengo que ver si hay otro hardlink apuntando a él.
                    // Pero 'readlink' es para symlinks. Para hardlinks, 'stat' te da el st_nlink (contador).
                    // Si st_nlink > 1, significa que hay otras referencias. 
                    // Mas optimo
                    
                    // para respetar el código y no romper lógica que quizás dependa de nombres:
                    // Mantengo escaneo manual, pero tener en cuenta que st_nlink en el bloque físico te dice esto directo.
                    
                    // código original usaba stat y basename.
                    //char *nombre_bloque_real = NULL;
                    // En código original hacía stat del archivo lógico. Pero stat sobre un hardlink devuelve info del archivo destino.
                    // Lo que hacía era: basename(ruta). Eso da el nombre del archivo lógico (ej: 0000.dat).
                    // Eso NO te dice a qué bloque físico apunta. 
                    
                    // CORRECCIÓN: Para saber a qué bloque apunta un hardlink, necesitamos ver si tienen el mismo inodo.
                    // Voy a mantener estructura de bucles pero corregir la verificación.
                    
                    struct stat stat_target;
                    struct stat stat_candidato;
                    
                    char *ruta_bloque_fisico_target = string_from_format("%s/physical_blocks/%s", punto_montaje_global, bloque_fisico_nombre);
                    
                    if (stat(ruta_bloque_fisico_target, &stat_target) == 0 && stat(ruta_hard_link_interno, &stat_candidato) == 0) {
                        if (stat_target.st_ino == stat_candidato.st_ino) {
                            encontrado_otro = true;
                            log_debug(logger, "Bloque %s referenciado también en %s:%s", bloque_fisico_nombre, nombre_file, entry_tag->d_name);
                        }
                    }
                    
                    free(ruta_bloque_fisico_target);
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
}

int op_truncar_file_tag(const char *file, const char *tag, uint32_t nuevo_tam, int query_id)
{
    log_info(logger, "##%d - Iniciando TRUNCATE para %s:%s a tamaño %u", query_id, file, tag, nuevo_tam);

    if (!file || !tag || query_id < 0)
    {
        log_error(logger, "##%d - TRUNCATE: Parámetros inválidos", query_id);
        return -1;
    }

    char *ruta_tag_dir = string_from_format("%s/files/%s/%s", punto_montaje_global, file, tag);
    struct stat st;
    if (stat(ruta_tag_dir, &st) != 0)
    {
        log_error(logger, "##%d - TRUNCATE: File:Tag %s:%s no existe", query_id, file, tag);
        free(ruta_tag_dir);
        return -1;
    }
    free(ruta_tag_dir);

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
        log_error(logger, "##%d - TRUNCATE: File:Tag %s:%s está en estado COMMITED, no se puede truncar", query_id, file, tag);
        config_destroy(metadata);
        free(ruta_meta);
        return -1;
    }

    uint32_t tam_actual = config_get_int_value(metadata, "TAMAÑO");
    char *bloques_str = config_get_string_value(metadata, "BLOCKS");

    t_list *bloques_fisicos_actuales = parsear_lista_bloques(bloques_str);

    uint32_t bloques_actuales_necesarios = (tam_actual + block_size_global - 1) / block_size_global;
    if (tam_actual == 0) bloques_actuales_necesarios = 0; // Corrección para tamaño 0
    
    uint32_t bloques_nuevos_necesarios = (nuevo_tam + block_size_global - 1) / block_size_global;
    if (nuevo_tam == 0) bloques_nuevos_necesarios = 0;

    char *ruta_logical_blocks_dir = string_from_format("%s/files/%s/%s/logical_blocks", punto_montaje_global, file, tag);
    int resultado = 0;

    if (bloques_nuevos_necesarios > bloques_actuales_necesarios)
    {
        log_info(logger, "##%d - TRUNCATE: Agregando %s:%s de %u bloques a %u bloques", query_id, file, tag, bloques_actuales_necesarios, bloques_nuevos_necesarios);

        for (int i = bloques_actuales_necesarios; i < bloques_nuevos_necesarios; i++) {
            // RESERVAR BLOQUE LIBRE
            int nuevo_bloque = bitmap_buscar_libre(bitmap_global);
            if (nuevo_bloque == -1) {
                log_error(logger, "##%d - TRUNCATE: Espacio insuficiente en filesystem", query_id);
                resultado = -1;
                break;
            }
            
            bitmap_ocupar(bitmap_global, nuevo_bloque);
            log_info(logger, "##%d - Bloque Físico Reservado - Número de Bloque: %d", query_id, nuevo_bloque);

            char *nombre_bloque_logico = string_from_format("%06d.dat", i);
            char *ruta_bloque_logico = string_from_format("%s/%s", ruta_logical_blocks_dir, nombre_bloque_logico);
            char *ruta_bloque_fisico = string_from_format("%s/physical_blocks/block%04d.dat", 
                                                         punto_montaje_global, nuevo_bloque);

            if (link(ruta_bloque_fisico, ruta_bloque_logico) == -1) {
                log_error(logger, "##%d - TRUNCATE: error creando hard link para bloque lógico %d - %s", 
                         query_id, i, strerror(errno));
                resultado = -1;
                free(nombre_bloque_logico); free(ruta_bloque_logico); free(ruta_bloque_fisico);
                break;
            }
            
            list_add(bloques_fisicos_actuales, (void *)(intptr_t)nuevo_bloque);
            free(nombre_bloque_logico);
            free(ruta_bloque_logico);
            free(ruta_bloque_fisico);
        }
    }
    else if (bloques_nuevos_necesarios < bloques_actuales_necesarios)
    {
        log_info(logger, "##%d - TRUNCATE: Achicando %s:%s de %u bloques a %u bloques", query_id, file, tag, bloques_actuales_necesarios, bloques_nuevos_necesarios);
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
                    log_info(logger, "##%d - %s:%s Se eliminó el hard link del bloque lógico %d al bloque físico %d", query_id, file, tag, i, bloque_fisico_a_liberar);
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
        char *bloques_str_nueva = serializar_lista_bloques(bloques_fisicos_actuales);
        
        char* nuevo_tam_str = string_itoa(nuevo_tam);
        config_set_value(metadata, "TAMAÑO", nuevo_tam_str);
        free(nuevo_tam_str);
        config_set_value(metadata, "BLOCKS", bloques_str_nueva);

        if (!config_save(metadata))
        {
            log_error(logger, "##%d - TRUNCATE: Error al guardar metadata.config de %s:%s", query_id, file, tag);
            resultado = -1;
        }
        else
        {
            log_info(logger, "##%d - File Truncado %s:%s - Tamaño: %u", query_id, file, tag, nuevo_tam);
        }
        free(bloques_str_nueva);
    }

    config_destroy(metadata);
    list_destroy(bloques_fisicos_actuales);
    free(ruta_meta);
    free(ruta_logical_blocks_dir);

    return resultado;
}

int op_eliminar_tag(const char* file, const char* tag, int query_id){
    
    log_info(logger, "##%d - Iniciando Eliminación del Tag %s:%s", query_id, file, tag);
    
    if(!file || !tag || query_id < 0){
        log_error(logger, "##%d - DELETE: Parámetros inválidos", query_id);
        return -1;
    }

    // Mutex para proteger la operación de eliminación completa
    pthread_mutex_lock(&mutex_file_operations);

    char* ruta_tag_dir = string_from_format("%s/files/%s/%s", punto_montaje_global, file, tag);
    struct stat st;
    if (stat(ruta_tag_dir, &st) != 0){
        log_error(logger, "##%d - DELETE: File:Tag %s:%s no existe", query_id, file, tag);
        free(ruta_tag_dir);
        // Liberar el mutex antes de retornar
        pthread_mutex_unlock(&mutex_file_operations);
        return -1;
    }

    char* ruta_meta = string_from_format("%s/metadata.config", ruta_tag_dir);
    t_config* metadata = config_create(ruta_meta);
    if(!metadata){
        log_error(logger, "##%d - DELETE: No se pudo leer metadata.config", query_id);
        free(ruta_meta);
        free(ruta_tag_dir);
        pthread_mutex_unlock(&mutex_file_operations);
        return -1;
    }

    char* bloques_str = config_get_string_value(metadata, "BLOCKS");
    t_list* bloques_fisicos_a_liberar = parsear_lista_bloques(bloques_str);

    bool error_duracion_proceso = false;
    for(int i =0; i < list_size(bloques_fisicos_a_liberar); i++){
        int bloque_fisico = (int)(intptr_t)list_get(bloques_fisicos_a_liberar,i);
        char* nombre_bloque_fisico = string_from_format("block%04d.dat", bloque_fisico);

        // Incluir la verificación de referencias
        pthread_mutex_lock(&mutex_bitmap);
        if(!bloque_fisico_tiene_otras_refs(nombre_bloque_fisico, file, tag)){
            bitmap_liberar(bitmap_global, bloque_fisico);
            log_info(logger, "##%d - Bloque Físico Liberado - Número de bloque: %d", query_id, bloque_fisico);
        }
        else {
            log_debug(logger, "##%d - Bloque Físico %d no se liberó porque tiene otras refs.", query_id, bloque_fisico);
        }
        pthread_mutex_unlock(&mutex_bitmap);

        free(nombre_bloque_fisico);
    }

    config_destroy(metadata);
    list_destroy(bloques_fisicos_a_liberar);
    free(ruta_meta);

    if(error_duracion_proceso){
        free(ruta_tag_dir);
        pthread_mutex_unlock(&mutex_file_operations);
        return -1;
    }

    int resultado_eliminacion = borrar_directorio_recursivo(ruta_tag_dir);
    if(resultado_eliminacion != 0){
        log_error(logger, "##%d - DELETE: Error al eliminar directorio de %s:%s - %s", query_id, file, tag, strerror(errno));
        free(ruta_tag_dir);
        pthread_mutex_unlock(&mutex_file_operations);
        return -1;
    }

    log_info(logger, "##%d- Tag Eliminado %s:%s", query_id, file, tag);
    free(ruta_tag_dir);

    pthread_mutex_unlock(&mutex_file_operations);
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
        errno =0;
        entry = readdir(dir);

        if(entry == NULL){
            if(errno != 0){
                log_error(logger, "Error al leer directorio '%s': %s", dir_path, strerror(errno));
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
                log_error(logger, "Error al borrar subdirectorio '%s'", ruta_hijo);
            }
            free(ruta_hijo);
        }
        else if(entry->d_type == DT_REG){
            ret = remove(ruta_hijo);
            if(ret != 0){
                log_error(logger, "Error eliminando archivo '%s'", ruta_hijo);
            }
        }
        //free(ruta_hijo);
    }
    closedir(dir);
    
    if (ret == 0) {
        ret = rmdir(dir_path);
        if (ret != 0) {
             log_error(logger, "Error al eliminar directorio vacío '%s': %s", dir_path, strerror(errno));
        }
    }

    return ret;
}

int op_escribir_bloque(const char* file, const char* tag, uint32_t bloque_logico, void* contenido, int query_id) {
    if(!file || !tag || query_id < 0) {
        log_error(logger, "##%d - WRITE: Parámetros inválidos", query_id);
        return -1;
    }

    // Mutex para proteger la operación de escritura completa
    pthread_mutex_lock(&mutex_file_operations);

    // 1. Verificar que el File:Tag existe y no está COMMITED
    char* ruta_meta = string_from_format("%s/files/%s/%s/metadata.config", punto_montaje_global, file, tag);
    t_config* metadata = config_create(ruta_meta);
    if(!metadata) {
        log_error(logger, "##%d - WRITE: File:Tag %s:%s no existe", query_id, file, tag);
        free(ruta_meta);
        pthread_mutex_unlock(&mutex_file_operations);
        return -1;
    }

    char* estado = config_get_string_value(metadata, "ESTADO");
    if(estado && strcmp(estado, "COMMITED") == 0) {
        log_error(logger, "##%d - WRITE: No se puede escribir en tag COMMITED", query_id);
        config_destroy(metadata);
        free(ruta_meta);
        pthread_mutex_unlock(&mutex_file_operations);
        return -1;
    }

    // 2. Obtener bloque físico actual
    char* bloques_str = config_get_string_value(metadata, "BLOCKS");
    t_list* bloques = parsear_lista_bloques(bloques_str);
    
    if(bloque_logico >= list_size(bloques)) {
        log_error(logger, "##%d - WRITE: Bloque lógico %u fuera de rango", query_id, bloque_logico);
        config_destroy(metadata);
        free(ruta_meta);
        list_destroy(bloques);
        pthread_mutex_unlock(&mutex_file_operations);
        return -1;
    }

    int bloque_fisico_actual = (int)(intptr_t)list_get(bloques, bloque_logico);

    // Copy-on-write
    char* nombre_bloque_actual = string_from_format("block%04d.dat", bloque_fisico_actual);
    bool tiene_otras_refs = bloque_fisico_tiene_otras_refs(nombre_bloque_actual, file, tag);
    
    int bloque_fisico_a_escribir = bloque_fisico_actual;
    
    if(tiene_otras_refs) {
        // Copy-on-write: necesitamos nuevo bloque físico
        // Mutex para bitmap
        pthread_mutex_lock(&mutex_bitmap);
        int nuevo_bloque = bitmap_buscar_libre(bitmap_global);
        if(nuevo_bloque != -1) {
            bitmap_ocupar(bitmap_global, nuevo_bloque);
        }
        pthread_mutex_unlock(&mutex_bitmap);
        
        if(nuevo_bloque == -1) {
            log_error(logger, "##%d - WRITE: No hay bloques libres para CoW", query_id);
            free(nombre_bloque_actual);
            config_destroy(metadata);
            free(ruta_meta);
            list_destroy(bloques);
            pthread_mutex_unlock(&mutex_file_operations);
            return -1;
        }
        
        bloque_fisico_a_escribir = nuevo_bloque;
        log_info(logger, "##%d - Bloque Físico Reservado (CoW) - Número: %d", query_id, nuevo_bloque);
        
        // Actualizar la lista en memoria
        list_replace(bloques, bloque_logico, (void*)(intptr_t)nuevo_bloque);
        
        // Actualizar Hard Link Lógico para que apunte al nuevo bloque
        char* ruta_hard_link = string_from_format("%s/files/%s/%s/logical_blocks/%06d.dat", punto_montaje_global, file, tag, bloque_logico);
        char* ruta_nuevo_fisico = string_from_format("%s/physical_blocks/block%04d.dat", punto_montaje_global, nuevo_bloque);
        
        unlink(ruta_hard_link); // Borramos el link viejo
        if(link(ruta_nuevo_fisico, ruta_hard_link) == -1) {
             log_error(logger, "##%d - WRITE: Error actualizando hardlink en CoW", query_id);
             // Aunque falló el link, el bloque ya fue ocupado. La consistencia del FS podría verse afectada.
             // Para mantener la consistencia, podríamos liberar el bloque recién ocupado si falla el link.
             pthread_mutex_lock(&mutex_bitmap);
             bitmap_liberar(bitmap_global, nuevo_bloque);
             pthread_mutex_unlock(&mutex_bitmap);
             free(ruta_hard_link);
             free(ruta_nuevo_fisico);
             free(nombre_bloque_actual);
             config_destroy(metadata);
             free(ruta_meta);
             list_destroy(bloques);
             pthread_mutex_unlock(&mutex_file_operations);
             return -1; // O manejar el error de otra manera
        }
        
        free(ruta_hard_link);
        free(ruta_nuevo_fisico);

        // Guardar metadata con el cambio de bloque
        char* nuevos_bloques_str = serializar_lista_bloques(bloques);
        config_set_value(metadata, "BLOCKS", nuevos_bloques_str);
        config_save(metadata);
        free(nuevos_bloques_str);
    }

    // Escribir contenido
    char* ruta_bloque = string_from_format("%s/physical_blocks/block%04d.dat", punto_montaje_global, bloque_fisico_a_escribir);
    FILE* f = fopen(ruta_bloque, "wb");
    if(!f) {
        log_error(logger, "##%d - WRITE: Error abriendo bloque físico %d", query_id, bloque_fisico_a_escribir);
        free(ruta_bloque); free(nombre_bloque_actual);
        config_destroy(metadata); free(ruta_meta); list_destroy(bloques);
        pthread_mutex_unlock(&mutex_file_operations);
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

    pthread_mutex_unlock(&mutex_file_operations);
    return 0;
}

int op_commit_file_tag(const char* file, const char* tag, int query_id) {
    if(!file || !tag || query_id < 0) {
        return -1;
    }

    // Mutex para proteger la operación de commit completa
    pthread_mutex_lock(&mutex_file_operations);

    if (blocks_hash_index == NULL) {
        blocks_hash_index = dictionary_create();
    }

    char* ruta_meta = string_from_format("%s/files/%s/%s/metadata.config", punto_montaje_global, file, tag);
    t_config* metadata = config_create(ruta_meta);
    if(!metadata) {
        free(ruta_meta);
        pthread_mutex_unlock(&mutex_file_operations);
        return -1;
    }

    // 1. Verificar que no esté ya COMMITED
    char* estado = config_get_string_value(metadata, "ESTADO");
    if(estado && strcmp(estado, "COMMITED") == 0) {
        log_info(logger, "##%d - COMMIT: File:Tag %s:%s ya está confirmado", query_id, file, tag);
        config_destroy(metadata);
        free(ruta_meta);
        pthread_mutex_unlock(&mutex_file_operations);
        return 0;
    }

    // 2. Obtener lista de bloques
    char* bloques_str = config_get_string_value(metadata, "BLOCKS");
    t_list* bloques = parsear_lista_bloques(bloques_str);
    // Nueva lista para almacenar bloques a liberar después del commit
    t_list* bloques_a_liberar_post_commit = list_create();
    bool hubo_cambios = false;
    int resultado = 0;

    // 3. Por cada bloque lógico, verificar deduplicación
    for(int i = 0; i < list_size(bloques); i++) {
        int bloque_fisico_actual = (int)(intptr_t)list_get(bloques, i);
        
        // Leer contenido del bloque físico actual
        char* ruta_bloque_actual = string_from_format("%s/physical_blocks/block%04d.dat", punto_montaje_global, bloque_fisico_actual);
        FILE* f = fopen(ruta_bloque_actual, "rb");
        if(!f) {
            free(ruta_bloque_actual);
            resultado = -1;
            continue; 
        }
        
        void* contenido = malloc(block_size_global);
        if(fread(contenido, 1, block_size_global, f) != block_size_global) {
             fclose(f);
             free(contenido);
             free(ruta_bloque_actual);
             resultado = -1;
             continue;
        }
        fclose(f);
        
        char* hash = hash_de_bloque(contenido, block_size_global);
        char* bloque_existente = bloque_fisico_por_hash(blocks_hash_index, hash);
        
        if(bloque_existente) {
            // Extraer número del bloque existente
            int bloque_fisico_existente;
            sscanf(bloque_existente, "block%d", &bloque_fisico_existente);
            
            if(bloque_fisico_existente != bloque_fisico_actual) {
                // DEDUPLICACIÓN
                // Liberar bloque físico actual si no tiene otras referencias
                // HACEMOS ESTO ANTES de intentar el link
                char* nombre_bloque_actual = string_from_format("block%04d.dat", bloque_fisico_actual);
                if(!bloque_fisico_tiene_otras_refs(nombre_bloque_actual, file, tag)) {
                    // Agregar el número del bloque a la lista temporal
                    int* bloque_a_liberar = malloc(sizeof(int));
                    *bloque_a_liberar = bloque_fisico_actual;
                    list_add(bloques_a_liberar_post_commit, bloque_a_liberar);
                    // No liberamos 'nombre_bloque_actual' aquí, se usa para la lógica de liberación
                }
                free(nombre_bloque_actual); // Liberamos el string temporal usado para la verificación

                char* ruta_logical_actual = string_from_format("%s/files/%s/%s/logical_blocks/%06d.dat", punto_montaje_global, file, tag, i);
                char* ruta_fisica_existente = string_from_format("%s/physical_blocks/block%04d.dat", punto_montaje_global, bloque_fisico_existente);
                
                // Reemplazar hard link
                unlink(ruta_logical_actual);
                if (link(ruta_fisica_existente, ruta_logical_actual) == -1) {
                    log_error(logger, "##%d - COMMIT: Error hardlink deduplicación", query_id);
                    free(ruta_logical_actual);
                    free(ruta_fisica_existente);
                    free(contenido);
                    free(hash);
                    free(ruta_bloque_actual);
                    // IMPORTANTE: Si el link falla, debemos quitar el bloque agregado a 'bloques_a_liberar_post_commit'
                    // si fue agregado en esta iteración. Suponiendo que se agregó al final.
                    if (hubo_cambios && list_size(bloques_a_liberar_post_commit) > 0) {
                         int* bloque_recien_agregado = (int*)list_remove(bloques_a_liberar_post_commit, list_size(bloques_a_liberar_post_commit) - 1);
                         free(bloque_recien_agregado); // Liberar el entero dinámico
                    }
                    resultado = -1;
                    continue;
                } else {
                    // Actualizar lista de bloques
                    list_replace(bloques, i, (void*)(intptr_t)bloque_fisico_existente);
                    hubo_cambios = true;
                    // Bloque ya marcado para liberación y agregado a la lista previamente
                }
                free(ruta_logical_actual);
                free(ruta_fisica_existente);
            }
        } else {
            // Agregar nuevo hash al índice
            char* nombre_bloque = string_from_format("block%04d", bloque_fisico_actual);
            // Mutex_blocks_hash
            pthread_mutex_lock(&mutex_blocks_hash);
            agregar_bloque_hash(blocks_hash_index, hash, nombre_bloque);
            pthread_mutex_unlock(&mutex_blocks_hash);
            free(nombre_bloque);
        }
        
        free(contenido);
        free(hash);
        free(ruta_bloque_actual);
        
        // Retardo por acceso a bloque
        int retardo_bloque = config_get_int_value(config, "RETARDO_ACCESO_BLOQUE");
        usleep(retardo_bloque * 1000);
    }

    // 4. Actualizar metadata solo si no hubo errores en la deduplicación
    if(resultado == 0) {
        if(hubo_cambios) {
            char* nuevos_bloques_str = serializar_lista_bloques(bloques);
            config_set_value(metadata, "BLOCKS", nuevos_bloques_str);
            free(nuevos_bloques_str);
        }
        
        config_set_value(metadata, "ESTADO", "COMMITED");
        config_save(metadata);
        
        // Guardar índice de hash actualizado
        pthread_mutex_lock(&mutex_blocks_hash);
        guardar_blocks_hash_index(punto_montaje_global, blocks_hash_index);
        pthread_mutex_unlock(&mutex_blocks_hash);
        
        log_info(logger, "##%d - Commit de File:Tag %s:%s", query_id, file, tag);
    }
    
    // 5. Liberar bloques marcados para liberación *solo si* el commit fue exitoso
    if (resultado == 0) {
        // Iterar sobre la lista de bloques a liberar y liberarlos en el bitmap
        for (int j = 0; j < list_size(bloques_a_liberar_post_commit); j++) {
            int* bloque_ptr = (int*)list_get(bloques_a_liberar_post_commit, j);
            int bloque_a_liberar = *bloque_ptr;

            // Liberar el bloque en el bitmap
            pthread_mutex_lock(&mutex_bitmap);
            bitmap_liberar(bitmap_global, bloque_a_liberar);
            log_info(logger, "##%d - Bloque Físico Liberado (Post-COMMIT) - Número de bloque: %d", query_id, bloque_a_liberar);
            pthread_mutex_unlock(&mutex_bitmap);

        }
        list_destroy_and_destroy_elements(bloques_a_liberar_post_commit, free);
    } else {
        list_destroy_and_destroy_elements(bloques_a_liberar_post_commit, free);
    }

    config_destroy(metadata);
    free(ruta_meta);
    list_destroy(bloques);

    pthread_mutex_unlock(&mutex_file_operations);
    return resultado;
}

void* op_leer_bloque(const char* file, const char* tag, uint32_t bloque_logico, int query_id) {
    if(!file || !tag || query_id < 0) return NULL;

    // Mutex para proteger la operación de lectura completa
    pthread_mutex_lock(&mutex_file_operations);

    char* ruta_meta = string_from_format("%s/files/%s/%s/metadata.config", punto_montaje_global, file, tag);
    t_config* metadata = config_create(ruta_meta);
    if(!metadata) {
        log_error(logger, "##%d - READ: File:Tag %s:%s no existe", query_id, file, tag);
        free(ruta_meta);
        pthread_mutex_unlock(&mutex_file_operations);
        return NULL;
    }

    // Obtener lista de bloques
    char* bloques_str = config_get_string_value(metadata, "BLOCKS");
    t_list* bloques = parsear_lista_bloques(bloques_str);
    
    if(bloque_logico >= list_size(bloques)) {
        log_error(logger, "##%d - READ: Bloque lógico %u fuera de rango", query_id, bloque_logico);
        config_destroy(metadata); free(ruta_meta); list_destroy(bloques);
        pthread_mutex_unlock(&mutex_file_operations);
        return NULL;
    }

    int bloque_fisico = (int)(intptr_t)list_get(bloques, bloque_logico);
    
    // Leer contenido del bloque físico
    char* ruta_bloque = string_from_format("%s/physical_blocks/block%04d.dat", punto_montaje_global, bloque_fisico);
    FILE* f = fopen(ruta_bloque, "rb");
    if(!f) {
        log_error(logger, "##%d - READ: No se pudo leer bloque físico %d", query_id, bloque_fisico);
        free(ruta_bloque); config_destroy(metadata); free(ruta_meta); list_destroy(bloques);
        pthread_mutex_unlock(&mutex_file_operations); // Liberar mutex antes de retornar
        return NULL;
    }
    
    void* contenido = malloc(block_size_global);
    fread(contenido, 1, block_size_global, f);
    fclose(f);
    
    // Aplicar retardo por acceso a bloque
    int retardo_bloque = config_get_int_value(config, "RETARDO_ACCESO_BLOQUE");
    usleep(retardo_bloque * 1000);
    
    log_info(logger, "##%d - Bloque Lógico Leído %s:%s - Número de Bloque: %u", query_id, file, tag, bloque_logico);
    
    free(ruta_bloque); config_destroy(metadata); free(ruta_meta); list_destroy(bloques);

    pthread_mutex_unlock(&mutex_file_operations);
    return contenido;
}

// OPERACIÓN TAG - Crear nuevo Tag copiando desde origen
int op_crear_tag(const char* file_origen, const char* tag_origen, 
                 const char* file_destino, const char* tag_destino, int query_id) {
    
    t_config* metadata_origen = NULL;
    char* ruta_meta_origen = NULL;
    char* ruta_tag_destino = NULL;

    if(!file_origen || !tag_origen || !file_destino || !tag_destino || query_id < 0) {
        log_error(logger, "##%d - TAG: Parámetros inválidos", query_id);
        return -1;
    }

    ruta_meta_origen = string_from_format("%s/files/%s/%s/metadata.config", punto_montaje_global, file_origen, tag_origen);
    metadata_origen = config_create(ruta_meta_origen);
    if(!metadata_origen) {
        log_error(logger, "##%d - TAG: File:Tag origen %s:%s no existe", query_id, file_origen, tag_origen);
        free(ruta_meta_origen);
        return -1;
    }

    ruta_tag_destino = string_from_format("%s/files/%s/%s", punto_montaje_global, file_destino, tag_destino);
    if(access(ruta_tag_destino, F_OK) == 0) {
        log_error(logger, "##%d - TAG: File:Tag destino %s:%s ya existe", query_id, file_destino, tag_destino);
        config_destroy(metadata_origen); free(ruta_meta_origen); free(ruta_tag_destino);
        return -1;
    }

    // Crear estructura destino
    char* ruta_file_destino = string_from_format("%s/files/%s", punto_montaje_global, file_destino);
    mkdir(ruta_file_destino, 0755); 
    mkdir(ruta_tag_destino, 0755);
    
    char* ruta_logical_destino = string_from_format("%s/logical_blocks", ruta_tag_destino);
    mkdir(ruta_logical_destino, 0755);

    // Copiar metadata
    char* ruta_meta_destino = string_from_format("%s/metadata.config", ruta_tag_destino);
    FILE* meta_dest = fopen(ruta_meta_destino, "w");
    
    uint32_t tamanio = config_get_int_value(metadata_origen, "TAMAÑO");
    char* bloques_str = config_get_string_value(metadata_origen, "BLOCKS");
    
    if(meta_dest) {
        fprintf(meta_dest, "TAMAÑO=%d\n", tamanio);
        fprintf(meta_dest, "BLOCKS=%s\n", bloques_str);
        fprintf(meta_dest, "ESTADO=WORK_IN_PROGRESS\n");
        fclose(meta_dest);
    }

    // Copiar hard links
    t_list* bloques = parsear_lista_bloques(bloques_str);
    for(int i = 0; i < list_size(bloques); i++) {
        char* nombre_bloque_logico = string_from_format("%06d.dat", i);
        char* ruta_bloque_logico_origen = string_from_format("%s/files/%s/%s/logical_blocks/%s", 
            punto_montaje_global, file_origen, tag_origen, nombre_bloque_logico);
        char* ruta_bloque_logico_destino = string_from_format("%s/%s", ruta_logical_destino, nombre_bloque_logico);

        // Crear hard link al mismo bloque físico
        if(link(ruta_bloque_logico_origen, ruta_bloque_logico_destino) == -1) {
            log_error(logger, "##%d - TAG: Error creando hard link", query_id);
        }

        free(nombre_bloque_logico); free(ruta_bloque_logico_origen); free(ruta_bloque_logico_destino);
    }

    // Éxito - limpiar recursos
    list_destroy(bloques);
    config_destroy(metadata_origen);
    free(ruta_meta_origen); free(ruta_tag_destino); free(ruta_file_destino); free(ruta_logical_destino); free(ruta_meta_destino);

    log_info(logger, "##%d - Tag creado %s:%s", query_id, file_destino, tag_destino);
    return 0;
}

// Helpers
t_list* parsear_lista_bloques(const char* bloques_str) {
    t_list* bloques = list_create();
    if(bloques_str && strlen(bloques_str) > 2) {
        char* copia = strdup(bloques_str + 1);
        copia[strlen(copia) - 1] = '\0';
        char** bloques_array = string_split(copia, ",");
        for(int i = 0; bloques_array[i] != NULL; i++) {
            list_add(bloques, (void*)(intptr_t)atoi(bloques_array[i]));
            free(bloques_array[i]);
        }
        free(bloques_array); free(copia);
    }
    return bloques;
}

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