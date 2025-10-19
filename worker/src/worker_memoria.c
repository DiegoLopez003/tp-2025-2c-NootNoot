#include "worker_memoria.h"
#include <stdlib.h>
#include <string.h> // Para strdup, strcmp
#include <commons/log.h>
#include <commons/collections/list.h>
#include <stdbool.h>
#include <stdint.h>

// ===================== CREACIÓN Y DESTRUCCIÓN ======================

t_memoria_worker* memoria_crear_cache(int tam_memoria_bytes, int tam_frame_bytes, char* algoritmo, t_log* logger) {
    t_memoria_worker* memoria = malloc(sizeof(t_memoria_worker));
    if (memoria == NULL) {
        log_error(logger, "No se pudo asignar memoria para la estructura t_memoria_worker.");
        return NULL;
    }

    memoria->paginas = list_create(); // Inicializa la lista auxiliar
    if (memoria->paginas == NULL) {
        log_error(logger, "No se pudo crear la lista auxiliar de páginas.");
        free(memoria);
        return NULL;
    }

    memoria->max_frames = (tam_frame_bytes > 0) ? (tam_memoria_bytes / tam_frame_bytes) : 0;
    if (memoria->max_frames == 0) {
        log_error(logger, "Tamaño de memoria (%d bytes) es menor que el tamaño de frame (%d bytes).", tam_memoria_bytes, tam_frame_bytes);
        list_destroy(memoria->paginas);
        free(memoria);
        return NULL;
    }

    memoria->frames = calloc(memoria->max_frames, sizeof(t_pagina));
    if (memoria->frames == NULL) {
        log_error(logger, "No se pudo asignar memoria para el arreglo de frames.");
        list_destroy(memoria->paginas);
        free(memoria);
        return NULL;
    }

    memoria->puntero = 0; // Iniciar puntero del reloj
    memoria->algoritmo = strdup(algoritmo);
    if (memoria->algoritmo == NULL) {
        log_error(logger, "No se pudo duplicar el nombre del algoritmo.");
        free(memoria->frames);
        list_destroy(memoria->paginas);
        free(memoria);
        return NULL;
    }

    memoria->logger = logger;
    pthread_mutex_init(&memoria->mutex, NULL);

    log_info(logger, "Memoria del Worker inicializada: tam=%d bytes, frame=%d bytes, max_frames=%d, algoritmo=%s", tam_memoria_bytes, tam_frame_bytes, memoria->max_frames, algoritmo);
    return memoria;
}

void memoria_destruir_cache(t_memoria_worker* memoria) {
    if (memoria != NULL) {
        if (memoria->frames != NULL) {
            // Liberar contenido de cada frame ocupado
            for (int i = 0; i < memoria->max_frames; i++) {
                if (memoria->frames[i].ocupado && memoria->frames[i].contenido != NULL) {
                    free(memoria->frames[i].contenido);
                }
            }
            free(memoria->frames);
        }
        if (memoria->paginas != NULL) {
            list_destroy(memoria->paginas); // Destruye la lista auxiliar
        }
        if (memoria->algoritmo != NULL) {
            free(memoria->algoritmo);
        }
        pthread_mutex_destroy(&memoria->mutex);
        free(memoria);
    }
}

// ===================== OPERACIONES ======================

t_pagina* memoria_buscar_bloque(t_memoria_worker* memoria, int id_bloque) {
    pthread_mutex_lock(&memoria->mutex);
    // Buscar en el arreglo de frames si el bloque está presente
    for (int i = 0; i < memoria->max_frames; i++) {
        if (memoria->frames[i].ocupado && memoria->frames[i].id_bloque == id_bloque) {
            pthread_mutex_unlock(&memoria->mutex);
            return &(memoria->frames[i]); // Retorna puntero al frame encontrado
        }
    }
    pthread_mutex_unlock(&memoria->mutex);
    return NULL; // Bloque no encontrado
}

void memoria_agregar_bloque(t_memoria_worker* cache, int id_bloque, void* contenido) {
    pthread_mutex_lock(&cache->mutex);
    // Buscar un marco libre
    for (int i = 0; i < cache->max_frames; i++) {
        if (!cache->frames[i].ocupado) {
            cache->frames[i].id_bloque = id_bloque;
            cache->frames[i].contenido = contenido;
            cache->frames[i].ocupado = true;
            cache->frames[i].bit_uso = true; // Recién cargado, se considera usado
            cache->frames[i].bit_modificado = false; // Recién cargado, no modificado
            // Opcional: Añadir a la lista auxiliar si se usa para otro propósito
            // list_add(cache->paginas, &(cache->frames[i])); // No es seguro si apuntar directamente
            log_debug(cache->logger, "Bloque %d agregado al marco %d.", id_bloque, i);
            pthread_mutex_unlock(&cache->mutex);
            return;
        }
    }

    // No hay marcos libres, se debe reemplazar
    log_debug(cache->logger, "No hay marcos libres. Intentando reemplazar...");
    memoria_reemplazar_bloque(cache, id_bloque, contenido);
    pthread_mutex_unlock(&cache->mutex);
}

void memoria_marcar_usado(t_memoria_worker* cache, int id_bloque, bool modificado) {
    pthread_mutex_lock(&cache->mutex);
    t_pagina* p = memoria_buscar_bloque(cache, id_bloque);
    if (p) {
        p->bit_uso = true;
        if (modificado) {
            p->bit_modificado = true;
        }
    }
    pthread_mutex_unlock(&cache->mutex);
}

// ===================== REEMPLAZO Y FLUSH ======================

int memoria_buscar_victima(t_memoria_worker* cache) {
    pthread_mutex_lock(&cache->mutex); // Asegura acceso exclusivo durante la búsqueda

    if (cache->max_frames == 0) {
        log_error(cache->logger, "No hay marcos disponibles en la memoria del Worker.");
        pthread_mutex_unlock(&cache->mutex);
        return -1;
    }

    // --- Lógica del algoritmo CLOCK-M con "dos pasadas" sobre el arreglo 'frames' ---
    bool segunda_pasada = false; // Bandera para indicar si ya se completó la primera pasada sin éxito
    int vueltas_completadas = 0; // Contador de vueltas completas (para seguridad)

    while (vueltas_completadas < 2) { // Máximo 2 vueltas: la primera y la segunda si es necesario
        // bool victima_encontrada = false; // Variable no usada, comentada o eliminada
        int iteraciones_en_vuelta = 0; // Contador para iteraciones dentro de una vuelta

        // Recorrer el arreglo de marcos desde el puntero actual
        while (iteraciones_en_vuelta < cache->max_frames) {
            t_pagina* p = &(cache->frames[cache->puntero]);

            // Si el marco no está ocupado, no puede ser víctima
            if (!p->ocupado) {
                cache->puntero = (cache->puntero + 1) % cache->max_frames;
                iteraciones_en_vuelta++;
                continue;
            }

            if (strcmp(cache->algoritmo, "CLOCK") == 0) {
                // Algoritmo CLOCK simple: solo revisa bit_uso
                if (!p->bit_uso) { // Clase (0, x)
                    int victima_frame = cache->puntero;
                    cache->puntero = (cache->puntero + 1) % cache->max_frames; // Avanzar puntero para la próxima
                    log_debug(cache->logger, "CLOCK: Víctima encontrada en marco %d (R=0).", victima_frame);
                    pthread_mutex_unlock(&cache->mutex); // Desbloquea antes de retornar
                    return victima_frame;
                }
                // Si bit_uso = 1, dar segunda oportunidad
                p->bit_uso = false;
            } else if (strcmp(cache->algoritmo, "CLOCK-M") == 0) {
                // Algoritmo CLOCK-M: revisa (bit_uso, bit_modificado)
                // Clase 0: (R=0, M=0)
                if (!p->bit_uso && !p->bit_modificado) {
                    int victima_frame = cache->puntero;
                    cache->puntero = (cache->puntero + 1) % cache->max_frames; // Avanzar puntero para la próxima
                    log_debug(cache->logger, "CLOCK-M: Víctima encontrada en marco %d (R=0, M=0).", victima_frame);
                    pthread_mutex_unlock(&cache->mutex); // Desbloquea antes de retornar
                    return victima_frame;
                }
                // Clase 1: (R=0, M=1) - Solo en la "segunda pasada"
                if (!p->bit_uso && p->bit_modificado && segunda_pasada) {
                    int victima_frame = cache->puntero;
                    cache->puntero = (cache->puntero + 1) % cache->max_frames; // Avanzar puntero para la próxima
                    log_debug(cache->logger, "CLOCK-M: Víctima encontrada en marco %d (R=0, M=1) en segunda pasada.", victima_frame);
                    pthread_mutex_unlock(&cache->mutex); // Desbloquea antes de retornar
                    return victima_frame;
                }
                // Clases 2 (R=1, M=0) y 3 (R=1, M=1): Dar segunda oportunidad
                if (p->bit_uso) {
                    p->bit_uso = false; // Quitar el bit de uso
                    log_debug(cache->logger, "CLOCK-M: Segunda oportunidad dada al marco %d (R=1, M=x).", cache->puntero);
                }
            } else {
                log_error(cache->logger, "Algoritmo de reemplazo desconocido: %s", cache->algoritmo);
                pthread_mutex_unlock(&cache->mutex); // Desbloquea antes de retornar
                return -1;
            }

            // Avanzar puntero circularmente
            cache->puntero = (cache->puntero + 1) % cache->max_frames;
            iteraciones_en_vuelta++;
        }

        // Si se completó una vuelta completa sin encontrar víctima en la primera pasada
        if (!segunda_pasada && strcmp(cache->algoritmo, "CLOCK-M") == 0) {
             segunda_pasada = true; // Marcar para iniciar la búsqueda de clase 1 en la próxima vuelta
             log_debug(cache->logger, "CLOCK-M: Primera pasada completada. Iniciando segunda pasada.");
             vueltas_completadas++; // Contar la primera vuelta
        } else {
            vueltas_completadas++; // Contar la vuelta (ya sea la primera o la segunda)
        }
    }

    // Si se completaron las 2 vueltas y no se encontró víctima, algo está mal
    // (por ejemplo, todas las páginas están ocupadas y con R=1, o hay un error de lógica)
    log_error(cache->logger, "No se encontró víctima para reemplazo después de dos vueltas completas de CLOCK-M.");
    log_error(cache->logger, "Esto puede suceder si todos los marcos ocupados tienen R=1.");
    pthread_mutex_unlock(&cache->mutex); // Desbloquea antes de retornar
    return -1; // Error o condición imposible de resolver en este contexto
}

void memoria_reemplazar_bloque(t_memoria_worker* memoria, int id_bloque_nuevo, void* contenido_nuevo) {
    // Buscar víctima
    int marco_victima_idx = memoria_buscar_victima(memoria);
    if (marco_victima_idx == -1) {
        log_error(memoria->logger, "No se pudo encontrar una víctima para reemplazar el bloque %d.", id_bloque_nuevo);
        // Opcional: manejar error de forma más robusta
        free(contenido_nuevo); // Liberar contenido nuevo si no se pudo cargar
        return;
    }

    t_pagina* pagina_victima = &(memoria->frames[marco_victima_idx]);

    // Si la víctima está modificada, hacer flush
    if (pagina_victima->bit_modificado) {
        log_debug(memoria->logger, "La víctima en marco %d (Bloque Lógico %d) está modificada. Flusheando antes de reemplazar.", marco_victima_idx, pagina_victima->id_bloque);
        memoria_flush_frame(memoria, pagina_victima);
        // El flush debería haber actualizado bit_modificado a false si fue exitoso
    }

    // Liberar contenido anterior del frame
    if (pagina_victima->contenido != NULL) {
        free(pagina_victima->contenido);
    }

    // Cargar nuevo bloque en el frame víctima
    pagina_victima->id_bloque = id_bloque_nuevo;
    pagina_victima->contenido = contenido_nuevo;
    pagina_victima->ocupado = true;
    pagina_victima->bit_uso = true; // Recién cargado, se considera usado
    pagina_victima->bit_modificado = false; // Recién cargado, no modificado (hasta que se escriba)

    log_debug(memoria->logger, "Bloque %d cargado en marco reemplazado %d.", id_bloque_nuevo, marco_victima_idx);
    // Opcional: Actualizar lista auxiliar si es necesaria
}

void memoria_flush_frame(t_memoria_worker* memoria, t_pagina* pagina) {
    // Enviar el contenido del frame a Storage
    // Esta función probablemente necesite información adicional como File:Tag
    // para comunicarse con Storage. Esto implica un diseño más complejo donde
    // la caché conozca File:Tag <-> marco o se maneje en otro lado (worker_query.c).
    // Por ahora, un placeholder.
    // int resultado = enviar_bloque_a_storage(file, tag, pagina->id_bloque, pagina->contenido);
    // if (resultado == 0) {
        pagina->bit_modificado = false; // Marcar como no modificado después de flush
        log_debug(memoria->logger, "Frame (Bloque Lógico %d) flusheado exitosamente.", pagina->id_bloque);
    // } else {
    //     log_error(memoria->logger, "Error al flushear frame (Bloque Lógico %d).", pagina->id_bloque);
    // }
}
