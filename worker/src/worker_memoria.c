#include "worker_memoria.h"
#include <stdlib.h>
#include <string.h>

/* ===================== CREACIÓN Y DESTRUCCIÓN ===================== */

t_memoria_worker* memoria_crear_cache(int tam_memoria_bytes,
                                      int tam_frame_bytes,
                                      char* algoritmo,
                                      t_log* logger) {
    t_memoria_worker* memoria = malloc(sizeof(t_memoria_worker));
    memoria->paginas = list_create();
    // calculamos cantidad de frames
    memoria->max_frames = (tam_frame_bytes > 0) ? (tam_memoria_bytes / tam_frame_bytes) : 0;
    memoria->frames = calloc(memoria->max_frames, sizeof(t_pagina));
    memoria->puntero = 0;
    memoria->algoritmo = strdup(algoritmo);
    memoria->logger = logger;
    pthread_mutex_init(&memoria->mutex, NULL);

    log_info(logger, "Memoria del Worker inicializada: tam=%d bytes, frame=%d bytes, max_frames=%d, algoritmo=%s",
             tam_memoria_bytes, tam_frame_bytes, memoria->max_frames, algoritmo);
    return memoria;
}

void memoria_destruir_cache(t_memoria_worker* memoria) {
    if (!memoria) return;
    for (int i = 0; i < list_size(memoria->paginas); i++) {
        t_pagina* p = list_get(memoria->paginas, i);
        free(p->contenido);
        free(p);
    }
    list_destroy(memoria->paginas);
    free(memoria->algoritmo);
    pthread_mutex_destroy(&memoria->mutex);
    free(memoria->frames);
    free(memoria);
}

/* ===================== OPERACIONES BÁSICAS ===================== */

t_pagina* memoria_buscar_bloque(t_memoria_worker* cache, int id_bloque) {
    for (int i = 0; i < list_size(cache->paginas); i++) {
        t_pagina* p = list_get(cache->paginas, i);
        if (p->id_bloque == id_bloque) return p;
    }
    return NULL;
}

void memoria_marcar_usado(t_memoria_worker* cache, int id_bloque, bool modificado) {
    pthread_mutex_lock(&cache->mutex);
    t_pagina* p = memoria_buscar_bloque(cache, id_bloque);
    if (p) {
        p->bit_uso = true;
        if (modificado) p->bit_modificado = true;
    }
    pthread_mutex_unlock(&cache->mutex);
}

void memoria_agregar_bloque(t_memoria_worker* cache, int id_bloque, void* contenido) {
    pthread_mutex_lock(&cache->mutex);

    if (list_size(cache->paginas) < cache->max_frames) {
        // Todavía hay lugar en la caché
        t_pagina* nueva = malloc(sizeof(t_pagina));
        nueva->id_bloque = id_bloque;
        nueva->bit_uso = true;
        nueva->bit_modificado = false;
        nueva->contenido = contenido;
        list_add(cache->paginas, nueva);
        log_info(cache->logger, "Bloque %d agregado a la caché.", id_bloque);
    } else {
        // No hay espacio -> aplicar reemplazo
        memoria_reemplazar_bloque(cache, id_bloque, contenido);
    }

    pthread_mutex_unlock(&cache->mutex);
}

/* ===================== ALGORITMO CLOCK / CLOCK-M ===================== */

int memoria_buscar_victima(t_memoria_worker* cache) {
    int size = list_size(cache->paginas);
    if (size == 0) return -1;

    int vueltas = 0;

    while (vueltas < 4) {
        t_pagina* p = list_get(cache->paginas, cache->puntero);

        // CLOCK: sólo revisa bit_uso
        if (strcmp(cache->algoritmo, "CLOCK") == 0) {
            if (!p->bit_uso) {
                int victima = cache->puntero;
                cache->puntero = (cache->puntero + 1) % size;
                return victima;
            }
            p->bit_uso = false;
        }
        // CLOCK-M: revisa (uso, modificado)
        else {
            switch (vueltas) {
                case 0:
                    // Primera pasada: (0,0)
                    if (!p->bit_uso && !p->bit_modificado) {
                        int victima = cache->puntero;
                        cache->puntero = (cache->puntero + 1) % size;
                        return victima;
                    }
                    break;
                case 1:
                    // Segunda pasada: (0,1)
                    if (!p->bit_uso && p->bit_modificado) {
                        int victima = cache->puntero;
                        cache->puntero = (cache->puntero + 1) % size;
                        return victima;
                    }
                    break;
                case 2:
                    // Tercera pasada: reset de bit_uso = 0
                    p->bit_uso = false;
                    break;
                case 3:
                    // Cuarta pasada: cualquier (0,x)
                    if (!p->bit_uso) {
                        int victima = cache->puntero;
                        cache->puntero = (cache->puntero + 1) % size;
                        return victima;
                    }
                    break;
            }
        }

        // Mover puntero circularmente
        cache->puntero = (cache->puntero + 1) % size;

        // Si completamos una vuelta, pasamos a la siguiente etapa
        if (cache->puntero == 0) vueltas++;
    }

    return -1; // No encontró víctima (raro, pero posible si todo está bloqueado)
}

void memoria_reemplazar_bloque(t_memoria_worker* cache, int id_bloque, void* contenido) {
    int victima_index = memoria_buscar_victima(cache);

    if (victima_index == -1) {
        log_error(cache->logger, "No se encontró víctima para reemplazo.");
        return;
    }

    t_pagina* victima = list_get(cache->paginas, victima_index);

    // Si estaba modificada, hacer flush antes de reemplazar
    if (victima->bit_modificado)
        memoria_flush_frame(cache, victima);

    log_info(cache->logger, "Reemplazando bloque %d por bloque %d.",
             victima->id_bloque, id_bloque);

    victima->id_bloque = id_bloque;
    victima->bit_uso = true;
    victima->bit_modificado = false;
    free(victima->contenido);
    victima->contenido = contenido;
}

/* ===================== FLUSH (simulado) ===================== */

void memoria_flush_frame(t_memoria_worker* cache, t_pagina* pagina) {
    log_info(cache->logger, "FLUSH del bloque %d al Storage (simulado).",
             pagina->id_bloque);
    // En el futuro, acá se haría la comunicación real con el Storage
}
