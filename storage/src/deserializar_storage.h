#ifndef DESERIALIZARSTORAGE_H_
#define DESERIALIZARSTORAGE_H_

#include<commons/log.h>
#include<commons/config.h>
#include<conexiones_servidor.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "main_storage_d.h"

t_worker *recibir_paquete_id(int socket_worker);
t_worker *paquete_deserializar(t_buffer *buffer);


#endif