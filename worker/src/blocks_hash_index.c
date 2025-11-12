// blocks_hash_index.c
#include "blocks_hash_index.h"

// Carga el archivo en un dictionary
t_dictionary* cargar_blocks_hash_index(const char* punto_montaje) {
    char* ruta = string_from_format("%s/blocks_hash_index.config", punto_montaje);
    FILE* f = fopen(ruta, "r");
    t_dictionary* index = dictionary_create();

    if (f == NULL) {
        //log_warning("No se encontró blocks_hash_index.config. Creando nuevo."); // Rompe esta linea
        fclose(fopen(ruta, "w")); // crea vacío
        free(ruta);
        return index;
    }

    char* linea = NULL;
    size_t len = 0;
    while (getline(&linea, &len, f) != -1) {
        string_trim(&linea);
        if (strlen(linea) == 0) continue;

        char* igual = strchr(linea, '=');
        if (igual == NULL) continue;

        *igual = '\0';
        char* hash = linea;
        char* bloque = igual + 1;

        dictionary_put(index, strdup(hash), strdup(bloque));
    }

    free(linea);
    fclose(f);
    free(ruta);
    return index;
}

// Guarda el dictionary al archivo (sobrescribe)
void guardar_blocks_hash_index(const char* punto_montaje, t_dictionary* index) {
    char* ruta = string_from_format("%s/blocks_hash_index.config", punto_montaje);
    FILE* f = fopen(ruta, "w");
    if (!f) {
        log_error("No se pudo abrir %s para escritura", ruta);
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

// Agrega una entrada nueva
void agregar_bloque_hash(t_dictionary* index, const char* hash, const char* bloque_fisico) {
    dictionary_put(index, strdup(hash), strdup(bloque_fisico));
}

// Calcula el hash MD5 de un bloque
char* hash_de_bloque(void* contenido, size_t tamanio) {
    // crypto_md5 espera un string terminado en \0, pero los bloques pueden tener \0 en el medio
    // Solución: creamos una copia con \0 al final
    char* copia = malloc(tamanio + 1);
    memcpy(copia, contenido, tamanio);
    copia[tamanio] = '\0';

    char* hash = crypto_md5(copia, tamanio);
    free(copia);
    return hash;
}