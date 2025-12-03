#ifndef BITMAP_H_
#define BITMAP_H_

#include <commons/bitarray.h>
#include <pthread.h>


extern t_log* logger;
extern pthread_mutex_t mutex_bitmap;

typedef struct {
    t_bitarray* bitarray;
    char* data;          
    size_t size_bytes;   
    int total_bits;      
    char* filepath;
} t_bitmap;

t_bitmap* bitmap_crear(const char* punto_montaje, int total_blocks);
void bitmap_ocupar(t_bitmap* bm, int bit_index);
void bitmap_liberar(t_bitmap* bm, int bit_index);
bool bitmap_esta_ocupado(t_bitmap* bm, int bit_index);
void bitmap_destruir(t_bitmap* bm);

int bitmap_buscar_libre(t_bitmap* bm);

#endif