#include "worker_memoria.h"
#include <stdlib.h>
#include <string.h> 
#include <commons/log.h>
#include <commons/collections/list.h>
#include <stdbool.h>
#include <stdint.h>

// ===================== DECLARACIONES ESTÁTICAS ======================
static t_pagina* memoria_buscar_bloque_sin_lock(t_memoria_worker* memoria, const char* file, const char* tag, int id_bloque);
static void _mover_pagina_al_final(t_memoria_worker* cache, t_pagina* pagina_a_mover);
static t_pagina* _obtener_victima_lru(t_memoria_worker* cache);

// ===================== FUNCIONES AUXILIARES LRU ======================

// Función para mover un nodo (página) al final de la lista LRU
static void _mover_pagina_al_final(t_memoria_worker* cache, t_pagina* pagina_a_mover) {
    int index = -1;
    for (int i = 0; i < list_size(cache->paginas); i++) {
        if (list_get(cache->paginas, i) == pagina_a_mover) {
            index = i;
            break;
        }
    }
    if (index != -1) { // Si la página está en la lista
        list_remove(cache->paginas, index); // Remover de la posición actual
        list_add(cache->paginas, pagina_a_mover); // Agregar al final
    } else {
        // Si no estaba, lo agregamos al final
        list_add(cache->paginas, pagina_a_mover);
    }
}

// Función para obtener la víctima LRU (el primer nodo de la lista)
static t_pagina* _obtener_victima_lru(t_memoria_worker* cache) {
    if (list_is_empty(cache->paginas)) {
        return NULL; 
    }
    return (t_pagina*)list_get(cache->paginas, 0); // El primer elemento es el LRU
}

// ===================== CREACIÓN Y DESTRUCCIÓN ======================

t_memoria_worker* memoria_crear_cache(int tam_memoria_bytes, int tam_frame_bytes, char* algoritmo, t_log* logger) {
    t_memoria_worker* memoria = malloc(sizeof(t_memoria_worker));
    if (memoria == NULL) {
        log_error(logger, "No se pudo asignar memoria para la estructura t_memoria_worker.");
        return NULL;
    }

    memoria->paginas = list_create(); // Inicializa la lista LRU
    if (memoria->paginas == NULL) {
        log_error(logger, "No se pudo crear la lista auxiliar de páginas.");
        free(memoria);
        return NULL;
    }

    if (tam_frame_bytes <= 0) {
        log_error(logger, "Tamaño de frame inválido: %d", tam_frame_bytes);
        list_destroy(memoria->paginas);
        free(memoria);
        return NULL;
    }

    memoria->max_frames = tam_memoria_bytes / tam_frame_bytes;
    memoria->frames = calloc(memoria->max_frames, sizeof(t_pagina));
    
    if (memoria->frames == NULL) {
        log_error(logger, "No se pudo asignar memoria para el arreglo de frames.");
        list_destroy(memoria->paginas);
        free(memoria);
        return NULL;
    }

    // Inicializar frames
    for (int i = 0; i < memoria->max_frames; i++) {
        memoria->frames[i].contenido = malloc(tam_frame_bytes);
        if (memoria->frames[i].contenido == NULL) {
            log_error(logger, "No se pudo asignar memoria para contenido del frame %d.", i);
            for(int j=0; j<i; j++) free(memoria->frames[j].contenido);
            free(memoria->frames);
            list_destroy(memoria->paginas);
            free(memoria);
            return NULL;
        }
        memoria->frames[i].id_bloque = -1;
        memoria->frames[i].path_archivo = NULL; // NUEVO: Init NULL
        memoria->frames[i].tag_archivo = NULL;  // NUEVO: Init NULL
        memoria->frames[i].ocupado = false;
        memoria->frames[i].bit_uso = false;
        memoria->frames[i].bit_modificado = false;
    }

    memoria->tam_frame = tam_frame_bytes;
    memoria->puntero = 0; 
    memoria->algoritmo = strdup(algoritmo);
    memoria->logger = logger;
    pthread_mutex_init(&memoria->mutex, NULL);

    log_info(logger, "Memoria Worker INIT: Size=%d, Frame=%d, MaxFrames=%d, Algo=%s", 
             tam_memoria_bytes, tam_frame_bytes, memoria->max_frames, algoritmo);
    return memoria;
}

void memoria_destruir_cache(t_memoria_worker* memoria) {
    if (memoria != NULL) {
        if (memoria->frames != NULL) {
            for (int i = 0; i < memoria->max_frames; i++) {
                if (memoria->frames[i].contenido) free(memoria->frames[i].contenido);
                // NUEVO: Liberar strings
                if (memoria->frames[i].path_archivo) free(memoria->frames[i].path_archivo);
                if (memoria->frames[i].tag_archivo) free(memoria->frames[i].tag_archivo);
            }
            free(memoria->frames);
        }
        if (memoria->paginas) list_destroy(memoria->paginas);
        if (memoria->algoritmo) free(memoria->algoritmo);
        
        pthread_mutex_destroy(&memoria->mutex);
        free(memoria);
    }
}

// ===================== OPERACIONES ======================

t_pagina* memoria_buscar_bloque(t_memoria_worker* memoria, const char* file, const char* tag, int id_bloque) {
    pthread_mutex_lock(&memoria->mutex);
    t_pagina* ret = memoria_buscar_bloque_sin_lock(memoria, file, tag, id_bloque);
    pthread_mutex_unlock(&memoria->mutex);
    return ret;
}

int memoria_agregar_bloque(t_memoria_worker* cache,const char* file,const char* tag,int id_bloque,
                            void* contenido){
    pthread_mutex_lock(&cache->mutex);

    // 1. Buscar marco libre
    for (int i = 0; i < cache->max_frames; i++) {
        if (!cache->frames[i].ocupado) {

            cache->frames[i].id_bloque = id_bloque;

            if (cache->frames[i].path_archivo) free(cache->frames[i].path_archivo);
            cache->frames[i].path_archivo = strdup(file);

            if (cache->frames[i].tag_archivo) free(cache->frames[i].tag_archivo);
            cache->frames[i].tag_archivo = strdup(tag);

            memcpy(cache->frames[i].contenido, contenido, cache->tam_frame);

            cache->frames[i].ocupado = true;
            cache->frames[i].bit_uso = true;
            cache->frames[i].bit_modificado = false;

            if (strcmp(cache->algoritmo, "LRU") == 0) {
                _mover_pagina_al_final(cache, &(cache->frames[i]));
            }

            log_info(cache->logger,
                "Bloque cargado en Marco %d: %s:%s Bloque %d",
                i, file, tag, id_bloque);

            int marco_asignado = i;
            pthread_mutex_unlock(&cache->mutex);
            return marco_asignado;
        }
    }

    // 2. Necesitamos reemplazo
    log_info(cache->logger,
        "Memoria llena. Reemplazo necesario para %s:%s Bloque %d",
        file, tag, id_bloque);

    int marco_reemplazado = memoria_reemplazar_bloque(
                                cache,
                                file,
                                tag,
                                id_bloque,
                                contenido);

    pthread_mutex_unlock(&cache->mutex);
    return marco_reemplazado; // marco reemplazado real
}

void memoria_marcar_usado(t_memoria_worker* cache, const char* file, const char* tag, int id_bloque, bool modificado) {
    pthread_mutex_lock(&cache->mutex);
    t_pagina* p = memoria_buscar_bloque_sin_lock(cache, file, tag, id_bloque);
    if (p) {
        p->bit_uso = true;
        if (modificado) {
            p->bit_modificado = true;
        }
        if (strcmp(cache->algoritmo, "LRU") == 0) {
             _mover_pagina_al_final(cache, p);
        }
    }
    pthread_mutex_unlock(&cache->mutex);
}

// ===================== REEMPLAZO Y FLUSH ======================

int memoria_buscar_victima(t_memoria_worker* cache) {
    if (cache->max_frames == 0) return -1;

    if (strcmp(cache->algoritmo, "LRU") == 0) {
        t_pagina* victima = _obtener_victima_lru(cache);
        if (victima != NULL) {
            // Calcular índice restando punteros
            int idx = (int)(victima - cache->frames);
            list_remove(cache->paginas, 0); // Sacar de la cola LRU
            return idx;
        }
        return -1;
    } 
    else if (strcmp(cache->algoritmo, "CLOCK-M") == 0) {
        // Algoritmo CLOCK-M
        int vueltas = 0;
        bool segunda_pasada = false;

        while (vueltas < 2) {
            int frames_revisados = 0;
            while (frames_revisados < cache->max_frames) {
                t_pagina* p = &cache->frames[cache->puntero];

                if (!p->ocupado) { // No debería ocurrir si está llena
                    cache->puntero = (cache->puntero + 1) % cache->max_frames;
                    frames_revisados++;
                    continue;
                }

                // Paso 1: Buscar (0,0)
                if (!segunda_pasada) {
                    if (!p->bit_uso && !p->bit_modificado) {
                        int victima = cache->puntero;
                        cache->puntero = (cache->puntero + 1) % cache->max_frames;
                        return victima;
                    }
                } 
                // Paso 2: Buscar (0,1) y bajar bit de uso
                else {
                    if (!p->bit_uso && p->bit_modificado) {
                        int victima = cache->puntero;
                        cache->puntero = (cache->puntero + 1) % cache->max_frames;
                        return victima;
                    }
                }

                // Si bit_uso=1, darle chance (bajar a 0)
                if (p->bit_uso) {
                    p->bit_uso = false;
                }

                cache->puntero = (cache->puntero + 1) % cache->max_frames;
                frames_revisados++;
            }
            
            if (!segunda_pasada) {
                segunda_pasada = true; // Fin primera vuelta
            } else {
                vueltas++; // Fin segunda vuelta
                // Reinicia ciclo si no encontró nada
            }
        }

        // Fallback (último recurso): devolver el actual
        int victima = cache->puntero;
        cache->puntero = (cache->puntero + 1) % cache->max_frames;
        return victima;
    }
    return -1;
}

int memoria_reemplazar_bloque(
        t_memoria_worker* memoria,
        const char* file,
        const char* tag,
        int id_bloque_nuevo,
        void* contenido_nuevo)
{
    int idx_victima = memoria_buscar_victima(memoria);
    if (idx_victima < 0) {
        log_error(memoria->logger,
            "Error: No se encontró víctima para reemplazo.");
        return -2;
    }

    t_pagina* pagina_victima = &memoria->frames[idx_victima];

    // Si está modificado → flush
    if (pagina_victima->bit_modificado) {
        log_info(memoria->logger,
            "Victima sucia (Marco %d). Ejecutando FLUSH...",
            idx_victima);

        memoria_flush_frame(memoria, pagina_victima);
        pagina_victima->bit_modificado = false;
    }

    // Liberar metadatos viejos
    if (pagina_victima->path_archivo)
        free(pagina_victima->path_archivo);
    if (pagina_victima->tag_archivo)
        free(pagina_victima->tag_archivo);

    // Guardar nuevos
    pagina_victima->path_archivo = strdup(file);
    pagina_victima->tag_archivo = strdup(tag);
    pagina_victima->id_bloque = id_bloque_nuevo;

    memcpy(pagina_victima->contenido, contenido_nuevo,
           memoria->tam_frame);

    pagina_victima->ocupado = true;
    pagina_victima->bit_uso = true;
    pagina_victima->bit_modificado = false;

    if (!strcmp(memoria->algoritmo, "LRU"))
        _mover_pagina_al_final(memoria, pagina_victima);

    return idx_victima;
}

void memoria_flush_frame(t_memoria_worker* memoria, t_pagina* pagina) {
    log_info(memoria->logger, "FLUSH: Enviando a Storage %s:%s Bloque %d", 
             pagina->path_archivo, pagina->tag_archivo, pagina->id_bloque);
}

// ===================== AUXILIARES INTERNAS ======================

static t_pagina* memoria_buscar_bloque_sin_lock(t_memoria_worker* memoria, const char* file, const char* tag, int id_bloque) {
    for (int i = 0; i < memoria->max_frames; i++) {
        if (memoria->frames[i].ocupado && 
            memoria->frames[i].id_bloque == id_bloque &&
            memoria->frames[i].path_archivo && 
            strcmp(memoria->frames[i].path_archivo, file) == 0 &&
            memoria->frames[i].tag_archivo &&
            strcmp(memoria->frames[i].tag_archivo, tag) == 0) {
            
            if (strcmp(memoria->algoritmo, "LRU") == 0) {
                 _mover_pagina_al_final(memoria, &(memoria->frames[i]));
            }
            return &(memoria->frames[i]);
        }
    }
    return NULL;
}

void memoria_eliminar_bloques(t_memoria_worker* memoria, const char* file, const char* tag) {
    if (!memoria || !file || !tag) return;

    pthread_mutex_lock(&memoria->mutex);

    log_info(memoria->logger,
             "Eliminando todas las páginas en memoria de %s:%s ...",
             file, tag);

    for (int i = list_size(memoria->paginas) - 1; i >= 0; i--) {
        t_pagina* p = list_get(memoria->paginas, i);

        if (p->ocupado &&
            p->path_archivo && strcmp(p->path_archivo, file) == 0 &&
            p->tag_archivo  && strcmp(p->tag_archivo,  tag)  == 0) {

            list_remove(memoria->paginas, i);   // solo borro referencia
        }
    }

    for (int i = 0; i < memoria->max_frames; i++) {
        t_pagina* frame = &memoria->frames[i];

        if (!frame->ocupado) continue;

        if (frame->path_archivo && strcmp(frame->path_archivo, file) == 0 &&
            frame->tag_archivo  && strcmp(frame->tag_archivo,  tag)  == 0) {

            log_info(memoria->logger,
                    "Se libera el Marco %d del File:%s Tag:%s",
                    i, file, tag);

            free(frame->path_archivo);
            free(frame->tag_archivo);

            frame->path_archivo = NULL;
            frame->tag_archivo = NULL;
            frame->id_bloque = -1;
            frame->ocupado = false;
            frame->bit_uso = false;
            frame->bit_modificado = false;

            // No borramos contenido → queda sucio, pero no importa porque ocupado=false
        }
    }
    pthread_mutex_unlock(&memoria->mutex);
}