#ifndef MAINSTORAGED_H_
#define MAINSTORAGED_H_

#include <commons/log.h>
#include <commons/config.h>
#include <commons/collections/dictionary.h>
#include "bitmap.h"
#include "blocks_hash_index.h"  // <- AGREGAR ESTE INCLUDE
#include <limits.h>  // Para PATH_MAX
#include <stdarg.h>
#include <pthread.h>

// VARIABLES GLOBALES (Extern)

extern t_log *logger;
extern t_config *config;
extern t_config *config_superblock;

// Estado del FileSystem
extern char *punto_montaje_global;
extern t_bitmap *bitmap_global;
extern int block_size_global;
extern t_dictionary *blocks_hash_index;

// Mutex globales
extern pthread_mutex_t mutex_bitmap;
extern pthread_mutex_t mutex_blocks_hash;

// ==========================================================
// PROTOTIPOS DEL MAIN
// ==========================================================

void iniciar_conexiones_worker(int socket_server);
void *atender_worker_storage(void *args);
void borrar_contenido_directorio(char* path);
int evaluar_valor(char* valor_string);
void consulta_fresh();
void limpiar_recursos();





#endif