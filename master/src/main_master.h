#ifndef MAINMASTER_H_
#define MAINMASTER_H_

#include<commons/log.h>
#include<commons/config.h>
#include"conexiones_servidor.h"
#include<deserealizacion_master.h>
#include<pthread.h>
#include<planificador_querys.h>
#include<semaphore.h>
#include "estructuras_master.h"
#include<commons/temporal.h>


extern int contador_workers_libres;

void *atender_querys(void* query);
void *atender_worker(void *args);
//void *atender_worker_interrupt(void *args);
void* iniciar_conexiones(void* socket_server);
void mostrar_lista(t_list* workers_conectados);
void liberar_worker(int idQ);


//void iterator(char* value);

#endif