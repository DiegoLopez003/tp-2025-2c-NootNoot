#ifndef WORKER_MEMORIA_H
#define WORKER_MEMORIA_H

#include <stdint.h>
#include <commons/log.h>

// -------------------------
// Estructuras
// -------------------------

typedef struct {
    int frame;          // número de frame en memoria
    int bit_uso;        // usado para CLOCK
    int bit_modificado; // usado si implementamos CLOCK-M
    int ocupado;        // si está ocupado el frame
} t_pagina;

typedef struct {
    void* memoria;      // puntero al malloc de la memoria principal
    int tam_memoria;    // bytes totales
    int tam_frame;      // tamaño de cada frame
    int cant_frames;    // cantidad de frames disponibles
    char* algoritmo;    // algoritmo de reemplazo ("CLOCK" / "LRU")

    t_pagina* tabla_paginas; // array con info de cada frame
    int puntero_clock;       // posición actual para CLOCK
} t_memoria_worker;

// -------------------------
// Funciones públicas
// -------------------------

t_memoria_worker* memoria_create(int tam_memoria, int tam_frame, char* algoritmo, t_log* logger);
void memoria_destroy(t_memoria_worker* mem);

void* memoria_leer(t_memoria_worker* mem, int frame, int offset, int size);
void memoria_escribir(t_memoria_worker* mem, int frame, int offset, void* data, int size);

int memoria_buscar_frame_libre(t_memoria_worker* mem);
int memoria_reemplazar_pagina(t_memoria_worker* mem);

#endif
