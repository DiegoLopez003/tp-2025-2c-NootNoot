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
#include "estructuras_storage.h"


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

#endif