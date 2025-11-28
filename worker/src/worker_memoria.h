#ifndef WORKER_MEMORIA_H
#define WORKER_MEMORIA_H

#include <commons/collections/list.h>
#include <commons/log.h>
#include <stdbool.h>
#include <pthread.h>

/*bloque/página en memoria del Worker*/
typedef struct {
    int id_bloque;
    
    // Identificación - dueño del marco
    char* path_archivo;  
    char* tag_archivo;

    bool ocupado;        // Indica si el marco está en uso
    bool bit_uso;        // Bit de uso (R) - Usado por CLOCK-M / LRU
    bool bit_modificado; // Bit de modificado (M/D) - Usado por CLOCK-M
    void* contenido;     // Contenido real del bloque
} t_pagina;

/* memoria caché del Worker*/
typedef struct {
    t_list* paginas;    // Lista auxiliar para LRU
    int max_frames;     // Cantidad total de marcos
    t_pagina* frames;   // Arreglo fijo de marcos (Memoria Real)
    int puntero;        // Puntero para CLOCK-M
    pthread_mutex_t mutex; 
    t_log* logger;      
    char* algoritmo;    // "LRU" o "CLOCK-M"
    int tam_frame;      // Tamaño de cada frame (block_size)
} t_memoria_worker;

/* Creación y destrucción */
t_memoria_worker* memoria_crear_cache(int tam_memoria_bytes, int tam_frame_bytes, char* algoritmo, t_log* logger);
void memoria_destruir_cache(t_memoria_worker* memoria);

/* Operaciones de Búsqueda y Carga */
// Ahora requieren file y tag para identificar unívocamente al bloque
t_pagina* memoria_buscar_bloque(t_memoria_worker* memoria, const char* file, const char* tag, int id_bloque);

int memoria_agregar_bloque(t_memoria_worker* cache,const char* file,const char* tag,int id_bloque,
                            void* contenido);
void memoria_marcar_usado(t_memoria_worker* memoria, const char* file, const char* tag, int id_bloque, bool modificado);

/* Internas (Reemplazo y Flush) */
int memoria_buscar_victima(t_memoria_worker* memoria);
int memoria_reemplazar_bloque(t_memoria_worker* memoria,const char* file,const char* tag,
                            int id_bloque_nuevo,void* contenido_nuevo);
void memoria_flush_frame(t_memoria_worker* memoria, t_pagina* pagina);

void memoria_eliminar_bloques(t_memoria_worker* memoria, const char* file, const char* tag);

#endif // WORKER_MEMORIA_H