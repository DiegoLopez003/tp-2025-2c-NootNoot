// blocks_hash_index.h
#ifndef BLOCKS_HASH_INDEX_H
#define BLOCKS_HASH_INDEX_H

#include <commons/string.h>
#include <commons/collections/dictionary.h>
#include <commons/log.h>
#include <commons/config.h>
#include <commons/crypto.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <commons/bitarray.h>
#include <conexiones_servidor.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <pthread.h>
#include "operaciones.h"
#include <limits.h>


// DECLARACIÓN FORWARD para t_bitmap (en lugar de incluir bitmap.h)
#include "bitmap.h"

// Declaraciones extern de variables globales
extern t_dictionary *blocks_hash_index;
extern char *punto_montaje_global;
extern t_bitmap* bitmap_global;  // Ahora funciona con la declaración forward
extern int block_size_global;
extern t_config* config;
extern t_log *logger;
extern t_config *config_superblock;

// Declarar mutex globales
extern pthread_mutex_t mutex_bitmap;
extern pthread_mutex_t mutex_hash_index;

//pthread_mutex_t mutex_hash_index = PTHREAD_MUTEX_INITIALIZER;

// Declaraciones de funciones

// Carga el archivo blocks_hash_index.config en un dictionary: hash -> "blockXXXX"
t_dictionary* cargar_blocks_hash_index(const char* punto_montaje);

// Guarda el dictionary de vuelta al archivo
void guardar_blocks_hash_index(const char* punto_montaje, t_dictionary* index);

// Obtiene el nombre del bloque físico (ej: "block0003") a partir de un hash
// Retorna NULL si no existe
char* bloque_fisico_por_hash(t_dictionary* index, const char* hash);

// Agrega una entrada (hash, "blockXXXX") al índice (en memoria y persistente)
void agregar_bloque_hash(t_dictionary* index, const char* hash, const char* bloque_fisico);

// Genera el hash MD5 de un bloque de datos (de tamaño block_size)
char* hash_de_bloque(void* contenido, size_t tamanio);

#endif