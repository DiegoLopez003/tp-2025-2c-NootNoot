#ifndef MAINMASTER_H_
#define MAINMASTER_H_

#include<commons/log.h>
#include<commons/config.h>
#include"conexiones_servidor.h"
#include<deserealizacion_master.h>
#include<pthread.h>
#include<planificador_querys.h>
#include<semaphore.h>

extern t_list *workers_conectados;
extern t_list *cola_querys_ready;
extern t_list *querys_exec;

extern int contador_workers_libres;

extern sem_t sem_inicio_planificacion;
extern sem_t sem_hay_querys;
extern sem_t sem_hay_workers;
extern sem_t avanzar;

extern sem_t mutex_workers;
extern sem_t mutex_querys;



void inicializar_estructuras();
void *atender_conexiones_cliente(void* args_conexion);
void *atender_querys(void* socket_server);
void *atender_worker(void *socket_server);
void* iniciar_conexiones(void* socket_server);
void mostrar_lista(t_list* workers_conectados);

//void iterator(char* value);

#endif