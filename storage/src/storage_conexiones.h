#ifndef STORAGE_CONEXIONES_H_
#define STORAGE_CONEXIONES_H_

#include <pthread.h>
#include "operaciones.h"
#include "conexiones_servidor.h"
#include "serializacion_envio.h"
#include "paquete.h"

// Estructura para pasar argumentos al hilo del worker
typedef struct {
    char* id_worker;
    int len_id;
    char* modulo;
    int len_modulo;
    int query_id;
    int socket_cliente;
} t_workerStorage;

/**
 * @brief Inicia el bucle principal de aceptación de clientes (Workers).
 * @param socket_server Socket del servidor Storage ya en modo listen.
 */
void iniciar_conexiones_worker(int socket_server);

#endif