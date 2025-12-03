// operaciones.c
#include "operaciones.h"

#include <pthread.h>
#include <commons/crypto.h>    // para hash_de_bloque
#include <sys/stat.h>
#include <fcntl.h>
#include <inttypes.h>
#include <errno.h>

// Externs de mutex (definidos en main_storage_d.c)
extern pthread_mutex_t mutex_bitmap;
extern pthread_mutex_t mutex_blocks_hash;

// --------------------------
//  Helpers de paths & I/O
// --------------------------
static char* path_files_dir(const char* file) {
    return string_from_format("%s/files/%s", punto_montaje_global, file);
}
static char* path_tag_dir(const char* file, const char* tag) {
    return string_from_format("%s/files/%s/%s", punto_montaje_global, file, tag);
}
static char* path_logical_block(const char* file, const char* tag, int index) {
    return string_from_format("%s/files/%s/%s/logical_blocks/%06d.dat", punto_montaje_global, file, tag, index);
}
static char* path_physical_block(int index) {
    return string_from_format("%s/physical_blocks/block%04d.dat", punto_montaje_global, index);
}
static char* path_metadata(const char* file, const char* tag) {
    return string_from_format("%s/files/%s/%s/metadata.config", punto_montaje_global, file, tag);
}

// --------------------------
//  Small utilities
// --------------------------
static bool safe_mkdir(const char* path) {
    if (mkdir(path, 0755) == -1) {
        if (errno == EEXIST) return true;
        log_error(logger, "mkdir fallo %s : %s", path, strerror(errno));
        return false;
    }
    return true;
}

static void *xmalloc(size_t s) {
    void *p = malloc(s);
    if (!p) {
        log_error(logger, "malloc failed");
        exit(EXIT_FAILURE);
    }
    return p;
}

// --------------------------
//  Serialización de blocks
// --------------------------
bool es_lista_bloques_valida(const char* str) {
    if (!str) return false;
    size_t len = strlen(str);
    return len >= 2 && str[0] == '[' && str[len-1] == ']';
}

char* extraer_contenido(const char* str) {
    size_t len = strlen(str);
    return strndup(str + 1, len - 2);
}

t_list* parsear_lista_bloques(const char* bloques_str) {
    t_list* bloques = list_create();
    if (!bloques_str) return bloques;
    if (!es_lista_bloques_valida(bloques_str)) return bloques;

    char* contenido = extraer_contenido(bloques_str);
    char** partes = string_split(contenido, ",");

    for (int i = 0; partes[i] != NULL; i++) {
        int val = atoi(partes[i]);
        list_add(bloques, (void*)(intptr_t)val);
    }
    string_iterate_lines(partes, free);
    free(partes);
    free(contenido);
    return bloques;
}

char* serializar_lista_bloques(t_list* bloques) {
    char* resultado = string_new();
    string_append(&resultado, "[");
    for (int i = 0; i < list_size(bloques); ++i) {
        if (i) string_append(&resultado, ",");
        char* tmp = string_itoa((int)(intptr_t)list_get(bloques, i));
        string_append(&resultado, tmp);
        free(tmp);
    }
    string_append(&resultado, "]");
    return resultado;
}

// --------------------------
//  Hash (MD5) del bloque
// --------------------------
char* hash_de_bloque(void* contenido, size_t tamanio) {
    // crypto_hash devuelve un string heap-allocated (hay que hacer free luego)
    return crypto_hash(contenido, tamanio);
}


// --------------------------
//  FS initialization (fresh or load existing)
// --------------------------
static void crear_initial_file(const char *punto_montaje, int block_size) {
    char *ruta_file = string_from_format("%s/files/initial_file", punto_montaje);
    char *ruta_tag = string_from_format("%s/files/initial_file/BASE", punto_montaje);
    char *ruta_logical = string_from_format("%s/files/initial_file/BASE/logical_blocks", punto_montaje);

    safe_mkdir(ruta_file);
    safe_mkdir(ruta_tag);
    safe_mkdir(ruta_logical);

    char *ruta_meta = string_from_format("%s/files/initial_file/BASE/metadata.config", punto_montaje);
    FILE *meta = fopen(ruta_meta, "w");
    if (meta) {
        fprintf(meta, "TAMAÑO=%d\nBLOCKS=[0]\nESTADO=WORK_IN_PROGRESS\n", block_size);
        fclose(meta);
    } else {
        log_error(logger, "No se pudo crear metadata initial_file: %s", ruta_meta);
    }
    free(ruta_meta);

    char *ruta_hard = string_from_format("%s/files/initial_file/BASE/logical_blocks/000000.dat", punto_montaje);
    char *ruta_bloque_fisico = string_from_format("%s/physical_blocks/block0000.dat", punto_montaje);

    if (link(ruta_bloque_fisico, ruta_hard) == -1) {
        log_error(logger, "Hard link initial_file fallo: %s", strerror(errno));
    }

    free(ruta_file); free(ruta_tag); free(ruta_logical);
    free(ruta_hard); free(ruta_bloque_fisico);
}


void inicializar_fs_fresh(const char *punto_montaje) {
    // Directorios base
    char *ruta_files = string_from_format("%s/files", punto_montaje);
    safe_mkdir(ruta_files);
    free(ruta_files);
    char *ruta_pb = string_from_format("%s/physical_blocks", punto_montaje);
    safe_mkdir(ruta_pb);
    free(ruta_pb);

    // Superblock (crear si no existe)
    char *ruta_sb = string_from_format("%s/superblock.config", punto_montaje);
    FILE *f_sb = fopen(ruta_sb, "r");
    if (!f_sb) {
        f_sb = fopen(ruta_sb, "w");
        if (f_sb) {
            fprintf(f_sb, "FS_SIZE=4096\nBLOCK_SIZE=128\n");
            fclose(f_sb);
        }
    } else fclose(f_sb);

    t_config *superblock = config_create(ruta_sb);
    if (!superblock) {
        log_error(logger, "No se pudo leer superblock.config");
        free(ruta_sb);
        return;
    }
    int fs_size = config_get_int_value(superblock, "FS_SIZE");
    int block_size = config_get_int_value(superblock, "BLOCK_SIZE");
    int total_blocks = fs_size / block_size;
    config_destroy(superblock);
    free(ruta_sb);

    // crear blocks_hash_index file vacío
    char *ruta_hash = string_from_format("%s/blocks_hash_index.config", punto_montaje);
    FILE *fh = fopen(ruta_hash, "w");
    if (fh) fclose(fh);
    free(ruta_hash);

    // bitmap + bloques
    pthread_mutex_lock(&mutex_bitmap);
    if (bitmap_global) bitmap_destruir(bitmap_global);
    bitmap_global = bitmap_crear(punto_montaje, total_blocks);
    if (bitmap_global) {
        bitmap_ocupar(bitmap_global, 0); // reservar bloque 0
        block_size_global = block_size;
    } else {
        log_error(logger, "Fallo crear bitmap en fresh");
    }
    pthread_mutex_unlock(&mutex_bitmap);

    if (physical_blocks_crear_todos(punto_montaje, fs_size, block_size) != 0) {
        log_error(logger, "Error creando physical blocks");
    }

    crear_initial_file(punto_montaje, block_size);
    log_info(logger, "FS inicializado (FRESH_START)");
}

void consulta_fresh() {
    char *punto_montaje = config_get_string_value(config, "PUNTO_MONTAJE");
    if (!punto_montaje) {
        log_error(logger, "PUNTO_MONTAJE no encontrado en config");
        return;
    }
    if (punto_montaje_global) free(punto_montaje_global);
    punto_montaje_global = strdup(punto_montaje);

    char *fresh_str = config_get_string_value(config, "FRESH_START");
    int val = evaluar_valor(fresh_str);
    if (val == 1) {
        borrar_contenido_directorio(punto_montaje);
        inicializar_fs_fresh(punto_montaje);
    } else if (val == 2) {
        // cargar blocks_hash_index si existe
        pthread_mutex_lock(&mutex_blocks_hash);
        if (blocks_hash_index) dictionary_destroy_and_destroy_elements(blocks_hash_index, free);
        blocks_hash_index = cargar_blocks_hash_index(punto_montaje);
        if (!blocks_hash_index) {
            blocks_hash_index = dictionary_create();
            log_warning(logger, "blocks_hash_index creado vacío");
        }
        pthread_mutex_unlock(&mutex_blocks_hash);

        // cargar superblock para bitmap
        char *ruta_sb = string_from_format("%s/superblock.config", punto_montaje);
        t_config *sb = config_create(ruta_sb);
        if (sb) {
            int fs_size = config_get_int_value(sb, "FS_SIZE");
            int block_size = config_get_int_value(sb, "BLOCK_SIZE");
            int total_blocks = fs_size / block_size;
            block_size_global = block_size;
            config_destroy(sb);
            free(ruta_sb);

            pthread_mutex_lock(&mutex_bitmap);
            if (bitmap_global) bitmap_destruir(bitmap_global);
            bitmap_global = bitmap_crear(punto_montaje, total_blocks);
            pthread_mutex_unlock(&mutex_bitmap);
        } else {
            log_error(logger, "No se pudo cargar superblock.config existente");
        }
    } else {
        log_warning(logger, "FRESH_START inválido: usar TRUE/FALSE");
    }
}

// --------------------------
//  CREATE
// --------------------------
int op_crear_file_tag(const char *file, const char *tag, int query_id) {
    if (!file || !tag) return -1;

    char *ruta_file = path_files_dir(file);
    char *ruta_tag = path_tag_dir(file, tag);
    char *ruta_logical = string_from_format("%s/logical_blocks", ruta_tag);
    char *ruta_meta = string_from_format("%s/metadata.config", ruta_tag);

    // crear file dir (si no existe)
    safe_mkdir(ruta_file);

    // crear tag y logical dir
    if (!safe_mkdir(ruta_tag)) { free(ruta_file); free(ruta_tag); free(ruta_logical); free(ruta_meta); return -1; }
    if (!safe_mkdir(ruta_logical)) { free(ruta_file); free(ruta_tag); free(ruta_logical); free(ruta_meta); return -1; }

    FILE *meta = fopen(ruta_meta, "w");
    if (!meta) {
        log_error(logger, "CREATE: no se pudo crear metadata");
        free(ruta_file); free(ruta_tag); free(ruta_logical); free(ruta_meta);
        return -1;
    }
    fprintf(meta, "TAMAÑO=0\nBLOCKS=[]\nESTADO=WORK_IN_PROGRESS\n");
    fclose(meta);

    free(ruta_file); free(ruta_tag); free(ruta_logical); free(ruta_meta);
    log_info(logger, "##%d - CREATE OK %s:%s", query_id, file, tag);
    return 0;
}

// --------------------------
//  TRUNCATE (extender / achicar)
// --------------------------
static int reservar_y_crear_logical(int index, const char* ruta_logical, int query_id) {
    // buscar bloque libre y ocuparlo
    pthread_mutex_lock(&mutex_bitmap);
    int nuevo = bitmap_buscar_libre(bitmap_global);
    if (nuevo == -1) {
        pthread_mutex_unlock(&mutex_bitmap);
        log_error(logger, "No hay bloques libres");
        return -1;
    }
    bitmap_ocupar(bitmap_global, nuevo);
    pthread_mutex_unlock(&mutex_bitmap);

    // crear fichero físico zero-fill
    char *ruta_fisica = path_physical_block(nuevo);
    FILE *f = fopen(ruta_fisica, "wb");
    if (f) {
        void *zeros = calloc(1, block_size_global);
        fwrite(zeros, 1, block_size_global, f);
        fclose(f);
        free(zeros);
    } else {
        log_error(logger, "No se pudo abrir bloque físico %s para escritura", ruta_fisica);
        free(ruta_fisica);
        // liberar bitmap
        pthread_mutex_lock(&mutex_bitmap);
        bitmap_liberar(bitmap_global, nuevo);
        pthread_mutex_unlock(&mutex_bitmap);
        return -1;
    }

    // crear hardlink logical -> physical
    char *nombre_logical = string_from_format("%06d.dat", index);
    char *ruta_logical_file = string_from_format("%s/%s", ruta_logical, nombre_logical);
    if (link(ruta_fisica, ruta_logical_file) == -1) {
        log_error(logger, "link fallo en truncate: %s", strerror(errno));
        free(ruta_fisica); free(nombre_logical); free(ruta_logical_file);
        return -1;
    }

    free(ruta_fisica); free(nombre_logical); free(ruta_logical_file);
    return nuevo;
}

int op_truncar_file_tag(const char *file, const char *tag, uint32_t nuevo_tam, int query_id) {
    if (!file || !tag) return -1;

    char *ruta_tag = path_tag_dir(file, tag);
    if (access(ruta_tag, F_OK) == -1) { free(ruta_tag); return -1; }

    char *ruta_meta = path_metadata(file, tag);
    t_config *meta = config_create(ruta_meta);
    if (!meta) { free(ruta_meta); free(ruta_tag); return -1; }

    char *bloques_str = config_get_string_value(meta, "BLOCKS");
    uint32_t tam_actual = config_get_int_value(meta, "TAMAÑO");

    t_list *bloques = parsear_lista_bloques(bloques_str);
    uint32_t actuales = (tam_actual == 0) ? 0 : ( (tam_actual + block_size_global -1) / block_size_global );
    uint32_t nuevos = (nuevo_tam == 0) ? 0 : ( (nuevo_tam + block_size_global -1) / block_size_global );

    char *ruta_logical = string_from_format("%s/logical_blocks", ruta_tag);
    int resultado = 0;

    if (nuevos > actuales) {
        // extender: crear nuevos logicals apuntando a bloques libres (zero filled)
        for (uint32_t i = actuales; i < nuevos; ++i) {
            int nuevo_fisico = reservar_y_crear_logical(i, ruta_logical, query_id);
            if (nuevo_fisico == -1) { resultado = -1; break; }
            list_add(bloques, (void*)(intptr_t)nuevo_fisico);
        }
    } else if (nuevos < actuales) {
        // achicar: eliminar logicals y liberar físicos si corresponde
        for (int i = actuales - 1; i >= (int)nuevos; --i) {
            if (i < list_size(bloques)) {
                int fisico = (int)(intptr_t)list_get(bloques, i);
                char *ruta_logical_file = path_logical_block(file, tag, i);
                // unlink logical
                if (unlink(ruta_logical_file) == -1) {
                    log_error(logger, "truncate unlink logical fallo %s", strerror(errno));
                }
                free(ruta_logical_file);

                // comprobar st_nlink de físico
                char *ruta_fisica = path_physical_block(fisico);
                struct stat st;
                if (stat(ruta_fisica, &st) == 0 && st.st_nlink == 1) {
                    pthread_mutex_lock(&mutex_bitmap);
                    bitmap_liberar(bitmap_global, fisico);
                    pthread_mutex_unlock(&mutex_bitmap);
                    log_info(logger, "Bloque liberado %d", fisico);
                }
                free(ruta_fisica);
                list_remove(bloques, i);
            }
        }
    }

    if (resultado == 0) {
        char *nuevos_str = serializar_lista_bloques(bloques);
        char *tam_str = string_itoa(nuevo_tam);
        config_set_value(meta, "TAMAÑO", tam_str); free(tam_str);
        config_set_value(meta, "BLOCKS", nuevos_str); free(nuevos_str);
        if (!config_save(meta)) resultado = -1;
    }

    list_destroy(bloques);
    config_destroy(meta);
    free(ruta_meta);
    free(ruta_logical);
    free(ruta_tag);
    return resultado;
}

// --------------------------
//  WRITE (COW)
 // --------------------------
static int obtener_bloque_fisico(t_config* metadata, uint32_t bloque_logico) {
    char *bloques_str = config_get_string_value(metadata, "BLOCKS");
    t_list *bloques = parsear_lista_bloques(bloques_str);
    if (bloque_logico >= list_size(bloques)) {
        list_destroy(bloques);
        return -1;
    }
    int fisico = (int)(intptr_t)list_get(bloques, bloque_logico);
    list_destroy(bloques);
    return fisico;
}

static bool bloque_fisico_unico(int fisico) {
    char *ruta = path_physical_block(fisico);
    struct stat st;
    if (stat(ruta, &st) != 0) { free(ruta); return false; }
    free(ruta);
    return (st.st_nlink == 1);
}

static bool escribir_bloque_fisico(int bloque_fisico, void* contenido) {
    char *ruta = path_physical_block(bloque_fisico);
    FILE *f = fopen(ruta, "r+b");
    free(ruta);
    if (!f) return false;
    fseek(f, 0, SEEK_SET);
    size_t w = fwrite(contenido, 1, block_size_global, f);
    fclose(f);
    return (w == (size_t)block_size_global);
}

bool reemplazar_bloque_en_metadata(t_config* metadata, uint32_t logico, int nuevo_fisico) {
    char *bloques_str = config_get_string_value(metadata, "BLOCKS");
    t_list *bloques = parsear_lista_bloques(bloques_str);
    if (logico >= list_size(bloques)) { list_destroy(bloques); return false; }
    list_replace(bloques, logico, (void*)(intptr_t)nuevo_fisico);
    char *nuevos = serializar_lista_bloques(bloques);
    config_set_value(metadata, "BLOCKS", nuevos);
    config_save(metadata);
    free(nuevos);
    list_destroy(bloques);
    return true;
}

int op_escribir_bloque(const char* file, const char* tag, uint32_t bloque_logico, void* contenido, int query_id) {
    if (!file || !tag || !contenido) return -1;

    char *ruta_meta = path_metadata(file, tag);
    t_config *meta = config_create(ruta_meta);
    if (!meta) { free(ruta_meta); return -1; }

    char *estado = config_get_string_value(meta, "ESTADO");
    if (estado && strcmp(estado, "COMMITED") == 0) {
        config_destroy(meta); free(ruta_meta);
        return -1;
    }

    int fisico_actual = obtener_bloque_fisico(meta, bloque_logico);
    if (fisico_actual == -1) { config_destroy(meta); free(ruta_meta); return -1; }

    // si es único, escribimos directamente; si no, COW
    if (bloque_fisico_unico(fisico_actual)) {
        if (!escribir_bloque_fisico(fisico_actual, contenido)) {
            config_destroy(meta); free(ruta_meta);
            return -1;
        }
    } else {
        // reservar nuevo
        pthread_mutex_lock(&mutex_bitmap);
        int nuevo = bitmap_buscar_libre(bitmap_global);
        if (nuevo == -1) { pthread_mutex_unlock(&mutex_bitmap); config_destroy(meta); free(ruta_meta); return -1; }
        bitmap_ocupar(bitmap_global, nuevo);
        pthread_mutex_unlock(&mutex_bitmap);

        // escribir nuevo físico
        if (!escribir_bloque_fisico(nuevo, contenido)) {
            pthread_mutex_lock(&mutex_bitmap);
            bitmap_liberar(bitmap_global, nuevo);
            pthread_mutex_unlock(&mutex_bitmap);
            config_destroy(meta); free(ruta_meta);
            return -1;
        }

        // reemplazar en metadata
        reemplazar_bloque_en_metadata(meta, bloque_logico, nuevo);
    }

    config_destroy(meta);
    free(ruta_meta);
    return 0;
}

// --------------------------
//  READ
// --------------------------
void* op_leer_bloque(const char* file, const char* tag, uint32_t bloque_logico, int query_id) {
    if (!file || !tag) return NULL;

    char *ruta_meta = path_metadata(file, tag);
    t_config *meta = config_create(ruta_meta);
    if (!meta) { free(ruta_meta); return NULL; }

    int fisico = obtener_bloque_fisico(meta, bloque_logico);
    config_destroy(meta);
    free(ruta_meta);
    if (fisico == -1) return NULL;

    char *ruta_fisica = path_physical_block(fisico);
    FILE *f = fopen(ruta_fisica, "rb");
    free(ruta_fisica);
    if (!f) return NULL;

    void *buf = malloc(block_size_global);
    size_t r = fread(buf, 1, block_size_global, f);
    fclose(f);
    if (r != (size_t)block_size_global) { free(buf); return NULL; }
    return buf;
}

// --------------------------
//  COMMIT (dedupe + persist hash index)
// --------------------------
static bool reemplazar_bloque_por_duplicado_local(const char* file, const char* tag, int bloque_logico,
                                                  int bloque_actual, int bloque_existente,
                                                  t_list* bloques, int query_id) {
    char *ruta_logical = string_from_format("%s/files/%s/%s/logical_blocks/%06d.dat", punto_montaje_global, file, tag, bloque_logico);
    char *ruta_fisica_existente = path_physical_block(bloque_existente);

    if (unlink(ruta_logical) == -1) {
        log_error(logger, "COMMIT unlink fallo: %s", strerror(errno));
        free(ruta_logical); free(ruta_fisica_existente);
        return false;
    }
    if (link(ruta_fisica_existente, ruta_logical) == -1) {
        log_error(logger, "COMMIT link fallo: %s", strerror(errno));
        free(ruta_logical); free(ruta_fisica_existente);
        return false;
    }

    list_replace(bloques, bloque_logico, (void*)(intptr_t)bloque_existente);

    // liberar antiguo si corresponde
    char *ruta_ant = path_physical_block(bloque_actual);
    struct stat st;
    if (stat(ruta_ant, &st) == 0 && st.st_nlink == 1) {
        pthread_mutex_lock(&mutex_bitmap);
        bitmap_liberar(bitmap_global, bloque_actual);
        pthread_mutex_unlock(&mutex_bitmap);
        log_info(logger, "Bloque liberado %d", bloque_actual);
    }
    free(ruta_ant);

    free(ruta_logical); free(ruta_fisica_existente);
    return true;
}

int op_commit_file_tag(const char* file, const char* tag, int query_id) {
    if (!file || !tag) return -1;

    char *ruta_meta = path_metadata(file, tag);
    t_config *meta = config_create(ruta_meta);
    if (!meta) { free(ruta_meta); return -1; }

    char *estado = config_get_string_value(meta, "ESTADO");
    if (estado && strcmp(estado, "COMMITED") == 0) { config_destroy(meta); free(ruta_meta); return 0; }

    char *bloques_str = config_get_string_value(meta, "BLOCKS");
    t_list *bloques = parsear_lista_bloques(bloques_str);

    bool hubo_cambios = false;
    int resultado = 0;

    for (int i = 0; i < list_size(bloques) && resultado == 0; ++i) {
        int fisico = (int)(intptr_t)list_get(bloques, i);

        // leer bloque
        char *ruta = path_physical_block(fisico);
        FILE *f = fopen(ruta, "rb");
        if (!f) { free(ruta); resultado = -1; break; }
        void *buf = malloc(block_size_global);
        size_t r = fread(buf, 1, block_size_global, f);
        fclose(f);
        free(ruta);
        if (r != (size_t)block_size_global) { free(buf); resultado = -1; break; }

        // hash
        char *h = hash_de_bloque(buf, block_size_global);
        free(buf);

        // buscar en index
        pthread_mutex_lock(&mutex_blocks_hash);
        char *exist = bloque_fisico_por_hash(blocks_hash_index, h);
        if (exist) {
            // parse nombre bloque existente -> numero
            int existente_num = -1;
            if (sscanf(exist, "block%04d", &existente_num) == 1 && existente_num >= 0) {
                if (existente_num != fisico) {
                    // reemplazar links y metadata
                    if (reemplazar_bloque_por_duplicado_local(file, tag, i, fisico, existente_num, bloques, query_id)) {
                        hubo_cambios = true;
                    }
                }
            }
            free(exist);
            // agregar hash para el bloque actual (si hace falta)
            // NOTA: en este caso, ya existe la entrada con mismo hash; pero dejamos consistencia
            // agregar_bloque_hash asegura idempotencia
            agregar_bloque_hash(blocks_hash_index, h, string_from_format("block%04d", fisico));
        } else {
            // no existe -> agregar
            char *name = string_from_format("block%04d", fisico);
            agregar_bloque_hash(blocks_hash_index, h, name);
            free(name);
        }
        pthread_mutex_unlock(&mutex_blocks_hash);

        free(h);

        // retardo acceso bloque (config)
        int retardo = config_get_int_value(config, "RETARDO_ACCESO_BLOQUE");
        if (retardo > 0) usleep(retardo * 1000);
    }

    // actualizar metadata
    if (resultado == 0) {
        if (hubo_cambios) {
            char *nuevos = serializar_lista_bloques(bloques);
            config_set_value(meta, "BLOCKS", nuevos);
            free(nuevos);
        }
        config_set_value(meta, "ESTADO", "COMMITED");
        if (!config_save(meta)) resultado = -1;
    }

    // persistir hash index
    pthread_mutex_lock(&mutex_blocks_hash);
    guardar_blocks_hash_index(punto_montaje_global, blocks_hash_index);
    pthread_mutex_unlock(&mutex_blocks_hash);

    list_destroy(bloques);
    config_destroy(meta);
    free(ruta_meta);
    return resultado;
}

// --------------------------
//  DELETE (tag)
// --------------------------
static int borrar_directorio_recursivo(const char* dir_path) {
    DIR* dir = opendir(dir_path);
    if (!dir) return -1;
    struct dirent* entry;
    int res = 0;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        char *child = string_from_format("%s/%s", dir_path, entry->d_name);
        if (entry->d_type == DT_DIR) {
            res = borrar_directorio_recursivo(child);
            if (res != 0) log_error(logger, "Error borrando %s", child);
            if (rmdir(child) != 0) { /*maybe empty*/ }
        } else {
            if (remove(child) != 0) log_error(logger, "remove fallo %s: %s", child, strerror(errno));
        }
        free(child);
    }
    closedir(dir);
    return 0;
}

int op_eliminar_tag(const char* file, const char* tag, int query_id) {
    if (!file || !tag) return -1;
    char *ruta_tag = path_tag_dir(file, tag);
    if (access(ruta_tag, F_OK) == -1) { free(ruta_tag); return -1; }

    char *ruta_meta = path_metadata(file, tag);
    t_config *meta = config_create(ruta_meta);
    if (!meta) { free(ruta_meta); free(ruta_tag); return -1; }

    char *bloques_str = config_get_string_value(meta, "BLOCKS");
    t_list *bloques = parsear_lista_bloques(bloques_str);
    config_destroy(meta);
    free(ruta_meta);

    // borrar archivos lógicos (hardlinks) y directorios
    if (borrar_directorio_recursivo(ruta_tag) != 0) {
        list_destroy(bloques);
        free(ruta_tag);
        return -1;
    }
    // borrar la carpeta tag
    if (rmdir(ruta_tag) != 0) {
        log_error(logger, "No se pudo rmdir tag %s", ruta_tag);
    }

    // verificar físicos que quedaron con st_nlink==1 -> liberar bitmap
    for (int i = 0; i < list_size(bloques); ++i) {
        int fis = (int)(intptr_t)list_get(bloques, i);
        char *ruta_fis = path_physical_block(fis);
        struct stat st;
        if (stat(ruta_fis, &st) == 0 && st.st_nlink == 1) {
            pthread_mutex_lock(&mutex_bitmap);
            bitmap_liberar(bitmap_global, fis);
            pthread_mutex_unlock(&mutex_bitmap);
            log_info(logger, "Bloque liberado %d", fis);
        }
        free(ruta_fis);
    }

    list_destroy(bloques);
    free(ruta_tag);
    log_info(logger, "##%d - DELETE OK %s:%s", query_id, file, tag);
    return 0;
}

// --------------------------
//  TAG (copiar tag con hardlinks)
// --------------------------
int op_crear_tag(const char* file_origen, const char* tag_origen,
                 const char* file_destino, const char* tag_destino, int query_id) {

    if (!file_origen || !tag_origen || !file_destino || !tag_destino) return -1;

    char *ruta_meta_origen = path_metadata(file_origen, tag_origen);
    t_config *meta_origen = config_create(ruta_meta_origen);
    if (!meta_origen) { free(ruta_meta_origen); return -1; }

    char *ruta_tag_dest = path_tag_dir(file_destino, tag_destino);
    if (access(ruta_tag_dest, F_OK) == 0) { config_destroy(meta_origen); free(ruta_meta_origen); free(ruta_tag_dest); return -1; }

    // crear dirs
    char *ruta_file_dest = path_files_dir(file_destino);
    safe_mkdir(ruta_file_dest);
    free(ruta_file_dest);

    if (!safe_mkdir(ruta_tag_dest)) { config_destroy(meta_origen); free(ruta_meta_origen); free(ruta_tag_dest); return -1; }
    char *ruta_logical_dest = string_from_format("%s/logical_blocks", ruta_tag_dest);
    if (!safe_mkdir(ruta_logical_dest)) { config_destroy(meta_origen); free(ruta_meta_origen); free(ruta_tag_dest); free(ruta_logical_dest); return -1; }

    // copiar metadata (WORK_IN_PROGRESS)
    char *ruta_meta_dest = string_from_format("%s/metadata.config", ruta_tag_dest);
    FILE *md = fopen(ruta_meta_dest, "w");
    if (!md) { config_destroy(meta_origen); free(ruta_meta_origen); free(ruta_tag_dest); free(ruta_logical_dest); free(ruta_meta_dest); return -1; }
    uint32_t tam = config_get_int_value(meta_origen, "TAMAÑO");
    char *bloques_str = config_get_string_value(meta_origen, "BLOCKS");
    fprintf(md, "TAMAÑO=%d\nBLOCKS=%s\nESTADO=WORK_IN_PROGRESS\n", tam, bloques_str);
    fclose(md);

    // copiar hardlinks de logical_blocks
    t_list *bloques = parsear_lista_bloques(bloques_str);
    for (int i = 0; i < list_size(bloques); ++i) {
        char *nombre = string_from_format("%06d.dat", i);
        char *src = string_from_format("%s/files/%s/%s/logical_blocks/%s", punto_montaje_global, file_origen, tag_origen, nombre);
        char *dst = string_from_format("%s/%s", ruta_logical_dest, nombre);
        if (link(src, dst) == -1) {
            log_error(logger, "TAG link fallo: %s", strerror(errno));
            free(nombre); free(src); free(dst);
            list_destroy(bloques);
            config_destroy(meta_origen);
            free(ruta_meta_origen);
            free(ruta_tag_dest); free(ruta_logical_dest); free(ruta_meta_dest);
            return -1;
        }
        free(nombre); free(src); free(dst);
    }

    list_destroy(bloques);
    config_destroy(meta_origen);
    free(ruta_meta_origen);
    free(ruta_tag_dest);
    free(ruta_logical_dest);
    free(ruta_meta_dest);
    log_info(logger, "##%d - TAG OK %s:%s -> %s:%s", query_id, file_origen, tag_origen, file_destino, tag_destino);
    return 0;
}

