#ifndef PLANIFICADORQUERYS_H_
#define PLANIFICADORQUERYS_H_

#include<commons/log.h>
#include<commons/config.h>

#include"conexiones_servidor.h"
#include<deserealizacion_master.h>
#include<main_master.h>

extern t_config *config;

typedef enum{
    READY,
    EXEC,
    EXIT
}t_estado_query;

typedef struct{
    char* nombre_query;
    int length_nombre_query;
    int id_query;
    int program_counter;
    t_estado_query estado_actual;
    //t_list* querys;
    int prioridad;
}t_propQuery;

void planificador_corto_plazo();
void asignar_a_un_worker_y_ejecutar(t_list *workers, char *algoritmo, t_propQuery *query);
void cambiar_estado_query(t_propQuery *query, t_estado_query nuevo_estado);
int algoritmo_a_int(char *desdeLaConfig);
t_propQuery *crear_query_para_ready(char *nombre);
bool esta_libre(void* elem);
t_list *ordernar_segun_prioridad(t_list *cola_querys_ready);



#endif