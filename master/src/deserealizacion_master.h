#ifndef DESEREALIZACIONMASTER_H_
#define DESEREALIZACIONMASTER_H_

#include <commons/log.h>
#include <commons/config.h>

#include "conexiones_servidor.h"
#include "serializacion_envio.h"
#include "paquete.h"

typedef struct{
    char* nombre_query;
    uint32_t length_nombre_query;
    char* modulo;
    uint32_t length_modulo;
    uint8_t prioridad;
}t_handshakeQuery;

typedef struct{
    char* id_worker;
    int len_id_worker;
    char* modulo;
    int len_modulo;
}t_handshakeWorker;


void crear_paquete_y_enviar_worker(int socket_cliente, t_buffer *buffer);
//t_buffer *llenar_buffer_para_worker(t_paths *path);
//int recibir_cod_op(int socket_query, int cod);
int recibir_id_worker(int socket_worker);
//int paquete_deserealizar_int(t_buffer* buffer);

t_paquete* recibir_paquete_completo(int socket_fd);
t_handshakeWorker *recibir_paquete_handshake_worker(t_paquete* paquete);
t_handshakeQuery *recibir_paquete_handshake_query(t_paquete* paquete);

#endif