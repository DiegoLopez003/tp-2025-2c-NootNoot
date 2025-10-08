#include "deserializar_storage.h"

t_worker *recibir_paquete_id(int socket_worker)
{
    t_paquete *paquete = malloc(sizeof(t_paquete));
    paquete->buffer = malloc(sizeof(t_buffer));
    int result_error = -1;
    //int result_ok = 0;

    recv(socket_worker, &(paquete->codigo_operacion), sizeof(int), 0); //esto se volvio a descomentar -- en revision si volverlo a comentar

    recv(socket_worker, &(paquete->buffer->size), sizeof(uint32_t), 0);
    paquete->buffer->stream = malloc(paquete->buffer->size);

    recv(socket_worker, paquete->buffer->stream, paquete->buffer->size, 0);

    if(paquete == NULL)
    {
        log_error(logger, "Error al recibir handshake de CPU");
		send(socket_worker, &result_error, sizeof(int), 0);
		return NULL;
    }
    if(paquete->codigo_operacion != ID_WORKER)
    {
        log_error(logger, "Código de operación desconocido para recibir el identificador de CPU");
		send(socket_worker, &result_error, sizeof(int), 0);
		eliminar_paquete(paquete);
		return NULL;
    }

    //t_paths *path = paquete_deserializar(paquete->buffer);
    t_worker id_worker = paquete_deserealizar_int(paquete->buffer);

    free(paquete->buffer->stream);
    free(paquete->buffer);
    free(paquete);

    return id_worker;
}

t_worker *paquete_deserializar(t_buffer *buffer)
{
    t_worker *worker = malloc(sizeof(t_worker));
    
    void *stream = buffer->stream;

    memcpy(&(worker->len_modulo), stream, sizeof(int));
    stream += sizeof(int);
    worker->modulo = malloc(worker->len_modulo);
    memcpy(worker->modulo, stream, worker->len_modulo);

    // Deserializamos los campos que tenemos en el buffer
    memcpy(&(worker->len_id), stream, sizeof(int));
    stream += sizeof(int);
    worker->id_worker = malloc(worker->len_id);
    memcpy(worker->id_worker, stream, worker->len_id);

    return worker;
}