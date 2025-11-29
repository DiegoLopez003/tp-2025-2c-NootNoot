// blocks_hash_index.c
#include "blocks_hash_index.h"

extern t_log* logger;  // Declarar que logger está definido en otro archivo

// Carga el archivo en un dictionary
////
t_dictionary* cargar_blocks_hash_index(const char* punto_montaje) {
    char* ruta = string_from_format("%s/blocks_hash_index.config", punto_montaje);
    FILE* f = fopen(ruta, "r");
    t_dictionary* index = dictionary_create();

    if (f == NULL) {
        log_warning(logger,"No se encontró blocks_hash_index.config. Creando nuevo índice vacío.");
        // Crear archivo vacío
        FILE* f_new = fopen(ruta, "w");
        if (f_new) fclose(f_new);
        free(ruta);
        return index;
    }

    // Verificar si el archivo está vacío
    fseek(f, 0, SEEK_END);
    long file_size = ftell(f);
    fseek(f, 0, SEEK_SET);
    
    if (file_size == 0) {
        log_info(logger, "blocks_hash_index.config está vacío");
        fclose(f);
        free(ruta);
        return index;
    }

    char* linea = NULL;
    size_t len = 0;
    while (getline(&linea, &len, f) != -1) {
        char* linea_procesar = strdup(linea);
        string_trim(&linea_procesar);

        if (strlen(linea_procesar) == 0) {
            free(linea_procesar); // Liberar la copia
            continue;
        }

        char* igual = strchr(linea_procesar, '=');
        if (igual == NULL) {
            log_warning(logger, "Línea inválida en blocks_hash_index: %s", linea_procesar);
            free(linea_procesar); // Liberar la copia
            continue;
        }

        *igual = '\0';
        
        char* hash_key = linea_procesar; 
        char* bloque_value = igual + 1;

        dictionary_put(index, hash_key, strdup(bloque_value));

        free(linea_procesar);
    }

    free(linea);
    fclose(f);
    free(ruta);
    return index;
}
////

// Guarda el dictionary al archivo (sobrescribe)
void guardar_blocks_hash_index(const char* punto_montaje, t_dictionary* index) {
    char* ruta = string_from_format("%s/blocks_hash_index.config", punto_montaje);
    FILE* f = fopen(ruta, "w");
    if (!f) {
        log_error(logger, "No se pudo abrir %s para escritura", ruta);
        free(ruta);
        return;
    }

    void guardar_linea(char* hash, void* bloque_ptr) {
        fprintf(f, "%s=%s\n", hash, (char*)bloque_ptr);
    }
    dictionary_iterator(index, (void*)guardar_linea);

    fclose(f);
    free(ruta);
}

// Busca bloque físico por hash
char* bloque_fisico_por_hash(t_dictionary* index, const char* hash) {
    return dictionary_get(index, (char*)hash);
}

void agregar_bloque_hash(t_dictionary* index, const char* hash, const char* bloque_fisico) {
    dictionary_put(index, (char*)hash, strdup(bloque_fisico)); 
}

// Calcula el hash MD5 de un bloque
char* hash_de_bloque(void* contenido, size_t tamanio) {
    return crypto_md5(contenido, tamanio);
}