#include "blocks_hash_index.h"

extern t_log* logger;
extern pthread_mutex_t mutex_hash_index;


static FILE* archivo_actual = NULL;

static FILE* abrir_o_crear(const char* ruta) {
    FILE* f = fopen(ruta, "r");
    if (f) return f;

    log_warning(logger, "No existe %s, creando...", ruta);
    FILE* nuevo = fopen(ruta, "w");
    if (nuevo) fclose(nuevo);
    return fopen(ruta, "r");
}

static bool vacio(FILE* f) {
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    return size == 0;
}

static void cargar_linea(t_dictionary* dic, char* linea) {
    string_trim(&linea);
    if (linea[0] == '\0') return;

    char* igual = strchr(linea, '=');
    if (!igual) {
        log_warning(logger, "Línea inválida: %s", linea);
        return;
    }

    *igual = '\0';
    dictionary_put(dic, strdup(linea), strdup(igual + 1));
}

static void leer_archivo(FILE* f, t_dictionary* dic) {
    char* linea = NULL;
    size_t len = 0;

    while (getline(&linea, &len, f) != -1)
        cargar_linea(dic, linea);

    free(linea);
}

t_dictionary* cargar_blocks_hash_index(const char* punto_montaje) {

    char* ruta = string_from_format("%s/blocks_hash_index.config", punto_montaje);
    FILE* f = abrir_o_crear(ruta);

    t_dictionary* dic = dictionary_create();

    if (vacio(f))
        log_info(logger, "blocks_hash_index vacío");
    else
        leer_archivo(f, dic);

    fclose(f);
    free(ruta);
    return dic;
}

static void escribir_linea(char* hash, void* bloque_ptr) {
    fprintf(archivo_actual, "%s=%s\n", hash, (char*)bloque_ptr);
}

void guardar_blocks_hash_index(const char* punto_montaje, t_dictionary* index) {

    pthread_mutex_lock(&mutex_hash_index);

    char* ruta = string_from_format("%s/blocks_hash_index.config", punto_montaje);
    archivo_actual = fopen(ruta, "w");

    if (!archivo_actual) {
        log_error(logger, "No se pudo escribir %s", ruta);
        free(ruta);
        pthread_mutex_unlock(&mutex_hash_index);
        return;
    }

    // Ahora la firma es compatible
    dictionary_iterator(index, escribir_linea);

    fclose(archivo_actual);
    archivo_actual = NULL;

    free(ruta);
    pthread_mutex_unlock(&mutex_hash_index);
}

char* bloque_fisico_por_hash(t_dictionary* index, const char* hash) {
    pthread_mutex_lock(&mutex_hash_index);
    char* resultado = dictionary_get(index, (char*)hash);
    pthread_mutex_unlock(&mutex_hash_index);
    return resultado;
}

void agregar_bloque_hash(t_dictionary* index, const char* hash, const char* bloque) {
    pthread_mutex_lock(&mutex_hash_index);
    dictionary_put(index, strdup(hash), strdup(bloque));
    pthread_mutex_unlock(&mutex_hash_index);
}

char* hash_de_bloque(void* contenido, size_t size) {
    return crypto_md5(contenido, size);
}
