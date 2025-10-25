#ifndef MAINMASTER_H_
#define MAINMASTER_H_

#include<commons/log.h>
#include<commons/config.h>
#include"conexiones_servidor.h"
#include<deserealizacion_master.h>
#include<pthread.h>
#include<planificador_querys.h>

extern t_list *workers_conectados;
extern t_list *cola_querys_ready;
extern t_list *querys_exec;

extern int contador_workers_libres;


typedef struct{
    int id_worker;
    bool libre;
    bool cerrada;
    int socket_cliente;
}t_worker_conectada;

void inicializar_estructuras();
void *atender_conexiones_cliente(void* args_conexion);
void *atender_querys(void* socket_server);
void *atender_worker(void *socket_server);
void iniciar_conexiones(int socket_server);
void mostrar_lista(t_list* workers_conectados);

//void iterator(char* value);

#endif