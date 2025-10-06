#ifndef MAINQUERY_H_
#define MAINQUERY_H_

#include<commons/log.h>
#include<commons/config.h>
#include<utils/conexiones_cliente.h>
#include<serializacion_query.h>
#include<utils/serializacion_envio.h>



t_config* iniciar_config(void);
t_log* iniciar_logger(void);
void terminar_programa(int conexion, t_log* logger, t_config* config);

#endif