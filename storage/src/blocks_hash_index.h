// blocks_hash_index.h
#ifndef BLOCKS_HASH_INDEX_H
#define BLOCKS_HASH_INDEX_H

#include <commons/log.h>
#include <commons/config.h>
#include <commons/string.h>
#include <commons/collections/dictionary.h>
#include <commons/crypto.h>
#include <pthread.h>
#include "bitmap.h"

// Globals
extern t_log *logger;
extern char *punto_montaje_global;
extern t_bitmap *bitmap_global;
extern int block_size_global;
extern t_dictionary *blocks_hash_index;


// Mutex
extern pthread_mutex_t mutex_bitmap;
extern pthread_mutex_t mutex_hash_index;


// API del índice hash

t_dictionary* cargar_blocks_hash_index(const char* punto_montaje);
void guardar_blocks_hash_index(const char* punto_montaje, t_dictionary* index);

char* bloque_fisico_por_hash(t_dictionary* index, const char* hash);
void agregar_bloque_hash(t_dictionary* index, const char* hash, const char* bloque);

char* hash_de_bloque(void* contenido, size_t tamanio);


#endif