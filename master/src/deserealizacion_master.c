#include <deserealizacion_master.h>

t_paths *recibir_paquete_query(int socket_query)
{
    t_paquete *paquete = malloc(sizeof(t_paquete));
    paquete->buffer = malloc(sizeof(t_buffer));

    recv(socket_query, &(paquete->codigo_operacion), sizeof(uint8_t), 0);

    recv(socket_query, &(paquete->buffer->size), sizeof(uint32_t), 0);
    paquete->buffer->stream = malloc(paquete->buffer->size);
    recv(socket_query, paquete->buffer->stream, paquete->buffer->size, 0);

    t_paths *path = paquete_deserializar(paquete->buffer);

    return path;
}

t_paths *paquete_deserializar(t_buffer *buffer)
{
    t_paths *path = malloc(sizeof(t_paths));

    void *stream = buffer->stream;
    // Deserializamos los campos que tenemos en el buffer
    memcpy(&(path->prioridad), stream, sizeof(uint8_t));
    stream += sizeof(uint8_t);

    memcpy(&(path->length_path_query), stream, sizeof(uint32_t));
    stream += sizeof(uint32_t);
    path->path_query = malloc(path->length_path_query);
    memcpy(path->path_query, stream, path->length_path_query);

    return path;
}