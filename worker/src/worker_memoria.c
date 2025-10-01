#include "worker_memoria.h"
#include <stdlib.h>
#include <string.h>

// Crear memoria del worker
t_memoria_worker* memoria_create(int tam_memoria, int tam_frame, char* algoritmo, t_log* logger) {
    t_memoria_worker* mem = malloc(sizeof(t_memoria_worker));
    mem->tam_memoria = tam_memoria;
    mem->tam_frame = tam_frame;
    mem->cant_frames = tam_memoria / tam_frame;
    mem->algoritmo = strdup(algoritmo);

    mem->memoria = malloc(tam_memoria);
    mem->puntero_clock = 0;

    mem->tabla_paginas = malloc(sizeof(t_pagina) * mem->cant_frames);
    for (int i = 0; i < mem->cant_frames; i++) {
        mem->tabla_paginas[i].frame = i;
        mem->tabla_paginas[i].bit_uso = 0;
        mem->tabla_paginas[i].bit_modificado = 0;
        mem->tabla_paginas[i].ocupado = 0;
    }

    return mem;
}

// Liberar memoria
void memoria_destroy(t_memoria_worker* mem) {
    if (!mem) return;
    free(mem->memoria);
    free(mem->tabla_paginas);
    free(mem->algoritmo);
    free(mem);
}

// Leer datos desde un frame+offset
void* memoria_leer(t_memoria_worker* mem, int frame, int offset, int size) {
    void* destino = malloc(size);
    void* origen = mem->memoria + frame * mem->tam_frame + offset;
    memcpy(destino, origen, size);
    return destino;
}

// Escribir datos en un frame+offset
void memoria_escribir(t_memoria_worker* mem, int frame, int offset, void* data, int size) {
    void* destino = mem->memoria + frame * mem->tam_frame + offset;
    memcpy(destino, data, size);

    mem->tabla_paginas[frame].ocupado = 1;
    mem->tabla_paginas[frame].bit_uso = 1;
    mem->tabla_paginas[frame].bit_modificado = 1;
}

// Buscar un frame libre
int memoria_buscar_frame_libre(t_memoria_worker* mem) {
    for (int i = 0; i < mem->cant_frames; i++) {
        if (!mem->tabla_paginas[i].ocupado) {
            return i;
        }
    }
    return -1; // no hay libre
}

// Reemplazo CLOCK (versión inicial)
int memoria_reemplazar_pagina(t_memoria_worker* mem) {
    while (1) {
        if (mem->tabla_paginas[mem->puntero_clock].bit_uso == 0) {
            int victima = mem->puntero_clock;
            mem->puntero_clock = (mem->puntero_clock + 1) % mem->cant_frames;
            return victima;
        } else {
            mem->tabla_paginas[mem->puntero_clock].bit_uso = 0;
            mem->puntero_clock = (mem->puntero_clock + 1) % mem->cant_frames;
        }
    }
}
