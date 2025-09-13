#ifndef DESEREALIZACIONMASTER_H_
#define DESEREALIZACIONMASTER_H_

#include <commons/log.h>
#include <commons/config.h>

#include <utils/conexiones_servidor.h>

typedef struct{
    char* path_query;
    uint32_t length_path_query;
    uint8_t prioridad;
}t_paths;


t_paths* recibir_paquete_query(int socket_query);
t_paths* paquete_deserializar(t_buffer* buffer);

#endif