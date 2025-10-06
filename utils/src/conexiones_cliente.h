#ifndef CONEXIONESCLIENTE_H_
#define CONEXIONESCLIENTE_H_

#include<stdlib.h>
#include<stdio.h>
#include<signal.h>
#include<unistd.h>
#include<netdb.h>
#include<string.h>
#include<sys/socket.h>
#include<commons/log.h>
#include<commons/config.h>
#include "paquete.h"
typedef enum
{
	MENSAJE,
	PAQUETE,
	MENSAJE_WORKER,
	MENSAJE_QUERY,
	MENSAJE_STORAGE,
	MENSAJE_MASTER,
	ID_WORKER
}op_code;

typedef struct
{
	uint32_t size;
	uint32_t offset;
	void* stream;
} t_buffer;

typedef struct
{
	op_code codigo_operacion;
	t_buffer* buffer;
} t_paquete;

extern t_log* logger;

int crear_conexion(char* ip, char* puerto);
void enviar_mensaje(char* mensaje, int socket_cliente);
//t_paquete* crear_paquete(void);
//void agregar_a_paquete(t_paquete* paquete, void* valor, int tamanio);
//void enviar_paquete(t_paquete* paquete, int socket_cliente);
void liberar_conexion(int socket_cliente);
void eliminar_paquete(t_paquete* paquete);


void saludar(char* quien);

#endif
