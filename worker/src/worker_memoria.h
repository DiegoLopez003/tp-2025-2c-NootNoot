#ifndef WORKER_MEMORIA_H
#define WORKER_MEMORIA_H

#include <commons/collections/list.h>
#include <commons/log.h>
#include <stdbool.h>
#include <pthread.h> // Asumiendo que se usa mutex

/* Estructura que representa un bloque/página en la memoria del Worker*/
typedef struct {
    int id_bloque;
    bool ocupado; // Indica si el marco está en uso
    bool bit_uso; // Bit de uso (R)
    bool bit_modificado; // Bit de modificado (M/D)
    void* contenido;
} t_pagina;

/* Estructura que representa la memoria caché del Worker*/
typedef struct {
    t_list* paginas; // Lista auxiliar (puede usarse para otros fines)
    int max_frames;  // Cantidad total de marcos
    t_pagina* frames; // Arreglo fijo de marcos
    int puntero;      // Puntero para el algoritmo CLOCK-M
    pthread_mutex_t mutex; // Mutex para acceso concurrente (aunque en TP actual no es estrictamente necesario)
    t_log* logger;      // Logger
    char* algoritmo;    // "LRU", "CLOCK", "CLOCK-M"
} t_memoria_worker;

/* Creación y destrucción */
t_memoria_worker* memoria_crear_cache(int tam_memoria_bytes, int tam_frame_bytes, char* algoritmo, t_log* logger);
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