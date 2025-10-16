#ifndef WORKER_INSTRUCCIONES_H
#define WORKER_INSTRUCCIONES_H

#include <commons/collections/list.h>
#include <commons/log.h>
#include <stdint.h>
#include <stdbool.h>
#include <pthread.h>
#include <commons/collections/dictionary.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <commons/string.h>
#include <ctype.h>

typedef struct t_worker t_worker; 

typedef enum {
    INSTR_CREATE,
    INSTR_TRUNCATE,
    INSTR_WRITE,
    INSTR_READ,
    INSTR_TAG,
    INSTR_COMMIT,
    INSTR_FLUSH,
    INSTR_DELETE,
    INSTR_END,
    INSTR_INVALID
} t_tipo_instruccion;


typedef struct {
    t_tipo_instruccion tipo;
    char* file;      // nombre del file
    char* tag;       // tag (ej: "BASE", "V2")
    char* file_destino;
    char* tag_destino;
    uint32_t base;    // dirección base (bytes) para READ/WRITE
    uint32_t size;    // tamaño en bytes (para READ/TRUNCATE)
    char* contenido; // contenido (WRITE)
    int pc;
} t_instruccion;

typedef enum {
    FILE_STATE_WORK_IN_PROGRESS = 0,
    FILE_STATE_COMMITED = 1
} t_file_state;

typedef struct {
    char* file;
    char* tag;
    uint32_t size;             
    t_file_state state;
    t_dictionary* paginas;
} t_archivo_worker;

// carga instrucciones desde filepath, empezando desde start_pc (pc indicado por master)
t_list* worker_instrucciones_cargar(const char* filepath, int start_pc, t_log* logger);

// parsea una sola linea
t_instruccion* worker_instruccion_parsear_linea(const char* linea, t_log* logger, int pc);

// devuelve el nombre de la instrucción sin parámetros (para logs tipo FETCH)
const char* worker_instruccion_nombre_sin_param(const t_instruccion* instr);

void worker_instruccion_destroy(t_instruccion* instr);
void worker_instrucciones_destroy_list(t_list* instrucciones);

t_archivo_worker* archivo_worker_create(const char* file, const char* tag);
void archivo_worker_destroy(void* archivo_ptr);
t_archivo_worker* worker_archivo_buscar(t_worker* w, const char* file, const char* tag);
int worker_archivo_agregar(t_worker* w, t_archivo_worker* archivo);
int worker_archivo_eliminar(t_worker* w, const char* file, const char* tag);
int worker_archivo_truncar(t_worker* w, const char* file, const char* tag, uint32_t new_size);

#endif