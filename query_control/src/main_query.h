#ifndef MAINQUERY_H_
#define MAINQUERY_H_

#include<commons/log.h>
#include<commons/config.h>
#include"conexiones_cliente.h"
#include<serializacion_query.h>
#include"serializacion_envio.h"
#include "paquete.h"



t_config* iniciar_config(char* path_config);
t_log* iniciar_logger(void);
//void atender_mensajes_master(int conexion);
void terminar_programa(int conexion, t_log* logger, t_config* config);



#endif