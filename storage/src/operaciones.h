#ifndef OPERACIONES_H_
#define OPERACIONES_H_

#include<commons/log.h>
#include<commons/config.h>
#include<conexiones_servidor.h>
#include <sys/stat.h>
#include <sys/types.h>
#include<dirent.h>
#include <errno.h>
#include <commons/string.h>
#include <string.h>
#include "blocks_hash_index.h"
#include "main_storage_d.h"
#include "bitmap.h"

// Declarar variables globales como extern
extern t_config* config;
extern t_dictionary* blocks_hash_index;

// Declarar funciones auxiliares
t_list* parsear_lista_bloques(const char* bloques_str);
char* serializar_lista_bloques(t_list* bloques);

// Operaciones
int op_crear_file_tag(const char* file, const char* tag, int query_id);
int op_truncar_file_tag(const char* file, const char* tag, uint32_t nuevo_tam, int query_id);
int op_escribir_bloque(const char* file, const char* tag, uint32_t bloque_logico, void* contenido, int query_id);
void* op_leer_bloque(const char* file, const char* tag, uint32_t bloque_logico, int query_id);
int op_commit_file_tag(const char* file, const char* tag, int query_id);
int op_eliminar_tag(const char* file, const char* tag, int query_id);

int op_crear_tag(const char* file_origen, const char* tag_origen, const char* file_destino, const char* tag_destino, int query_id);
int reemplazar_bloque_por_duplicado(const char* , const char* , int ,int , int , t_list* , int );


/*
// Estados de los tags
typedef enum {
    WORK_IN_PROGRESS,
    COMMITED
} t_estado_tag;

// Metadata de cada tag
typedef struct {
    uint32_t tamanio;           // bytes
    t_estado_tag estado;        // WORK_IN_PROGRESS / COMMITED
    t_list* bloques_fisicos;    // lista de int (ids de bloques físicos)
} t_metadata;

// Representa un Tag dentro de un File
typedef struct {
    char* nombre_tag;
    t_metadata* metadata;
} t_tag;

// Representa un File dentro del FS lógico
typedef struct {
    char* nombre_file;
    t_list* tags; // lista de t_tag*
} t_file;

// Superblock global del FS
typedef struct {
    uint32_t fs_size;
    uint32_t block_size;
    uint32_t cant_bloques; // fs_size / block_size
} t_superblock;

// Operaciones
//void op_crear_file(char* file, char* tag);
int op_crear_file_tag(const char* file, const char* tag, int query_id);
int op_truncar_file_tag(const char* file, const char* tag, uint32_t nuevo_tam, int query_id);
int op_eliminar_tag(const char* file, const char* tag, int query_id);

void op_truncar(char* file, char* tag, int nuevo_tamanio);
void op_crear_tag(char* file_origen, char* tag_origen, char* file_destino, char* tag_destino);
void op_commit(char* file, char* tag);
void op_escribir_bloque(char* file, char* tag, int bloque_logico, char* data);
char* op_leer_bloque(char* file, char* tag, int bloque_logico);
void op_eliminar_tag(char* file, char* tag);
*/
#endif