#ifndef MAINSTORAGED_H_
#define MAINSTORAGED_H_

#include<commons/bitarray.h>
#include <commons/string.h>
#include<commons/log.h>
#include<commons/config.h>
#include<conexiones_servidor.h>
#include <sys/stat.h>
#include <sys/types.h>
#include<dirent.h>
#include<pthread.h>
//#include <deserializar_storage.h>
#include "operaciones.h"
#include "bitmap.h"
#include <limits.h>  // Para PATH_MAX
// main_storage_d.h
//#include "blocks_hash_index.h" // <-- añadir esta línea

// Declaraciones extern de variables globales
extern t_dictionary *blocks_hash_index; // <-- índice en memoria
extern char *punto_montaje_global; // <-- para acceso global
extern t_bitmap* bitmap_global;
extern int block_size_global;
extern t_config* config;
extern t_log *logger;
extern t_config *config_superblock;

typedef struct
{
    char* id_worker;
    int len_id;
    char* modulo;
    int len_modulo;
    int query_id;
    int socket_cliente;
}t_workerStorage;

//creo que no se usa
// typedef enum {
//     CREATE,
//     TRUNCATE,
//     WRITE,
//     READ,
//     TAG,
//     COMMIT,
//     DELETE,
// } t_tipo_operacion;

//void iterator(char* value)

void iniciar_conexiones_worker(int socket_server);
t_workerStorage* recibir_id_worker(int fd_cliente);
void *atender_worker_storage(void *args);
t_workerStorage *recibir_paquete_id(int socket_worker);
t_workerStorage *paquete_deserializar_s(t_buffer *buffer);


void borrar_contenido_directorio(char* path);
int evaluar_valor(char* valor_string);
void consulta_fresh();
void crear_contenido_directorio_nuevo();
void crear_primer_tag_file();
void limpiar_recursos();
int enviar_respuesta_segura(int , int , int );
void inicializar_estructuras_criticas();

#endif