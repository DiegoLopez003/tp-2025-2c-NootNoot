#ifndef WORKER_MEMORIA_H
#define WORKER_MEMORIA_H

#include <commons/collections/list.h>
#include <commons/log.h>
#include <stdbool.h>
#include <pthread.h>

/* Estructura que representa un bloque/página en la memoria del Worker */
typedef struct {
    int id_bloque;
    bool ocupado;
    bool bit_uso;
    bool bit_modificado;
    void* contenido;
} t_pagina;

/* Estructura que representa la memoria caché del Worker */
typedef struct {
    t_list* paginas;
    int max_frames;
    t_pagina* frames;         // cantidad de frames (marcos) en la caché
    int puntero;
    pthread_mutex_t mutex;
    t_log* logger;
    char* algoritmo;
} t_memoria_worker;

/* Firma pública: crearla con tam_total(bytes) y tam_frame(bytes) */
t_memoria_worker* memoria_crear_cache(int tam_memoria_bytes,
                                      int tam_frame_bytes,
                                      char* algoritmo,
                                      t_log* logger);

void memoria_destruir_cache(t_memoria_worker* memoria);

/* Operaciones */
t_pagina* memoria_buscar_bloque(t_memoria_worker* memoria, int id_bloque);
void memoria_agregar_bloque(t_memoria_worker* memoria, int id_bloque, void* contenido);
void memoria_marcar_usado(t_memoria_worker* memoria, int id_bloque, bool modificado);

/* Reemplazo y flush */
int memoria_buscar_victima(t_memoria_worker* memoria);
void memoria_reemplazar_bloque(t_memoria_worker* memoria, int id_bloque, void* contenido);
void memoria_flush_frame(t_memoria_worker* memoria, t_pagina* pagina);

#endif // WORKER_MEMORIA_H
