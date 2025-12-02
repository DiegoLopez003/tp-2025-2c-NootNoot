#include "serializacion_envio.h"
#include "main_storage_d.h"
#include "physical_blocks.h"  
#include "bitmap.h"
#include <errno.h>
//#define __attribute__(x)

pthread_mutex_t mutex_bitmap;
pthread_mutex_t mutex_hash_index;
pthread_mutex_t mutex_logs;

// Variables globales CORREGIDAS - INICIALIZACIÓN GLOBAL ANTES DE CUALQUIER OPERACIÓN
t_dictionary *blocks_hash_index = NULL;
char *punto_montaje_global = NULL;
t_bitmap* bitmap_global = NULL;
int block_size_global = 0;
t_config* config = NULL;
t_log *logger = NULL;
t_config *config_superblock = NULL;
//char* path_blocks=NULL;

//void asignandoPathBlock(){
//  path_blocks=string_from_format("%s/physical_blocks", punto_montaje_global);//coregir y ver donde lo puedo usar
//}


//para case write
static inline char* leer_string(void** );
static inline uint32_t leer_uint32(void** );
static inline void* copiar_contenido_bloque(void* , int , int , int* );
static inline void log_operacion(int , const char* , const char* , const char* , int );
static inline void enviar_y_loggear(int , int , int , const char* , const char* , const char* );
//para case read
static inline void log_operacion_read(int , const char* , const char* , uint32_t , int );
static inline void leer_parametros_read(void** , char** , char** , uint32_t* );
static inline void enviar_paquete_read_ok(int , void* );
static inline void enviar_paquete_read_error(int );
static inline void procesar_lectura(int , void* , int );

//para sincronizar logs
static inline void log_info_safe(t_log* logger, const char* mensaje, ...);
static inline void log_error_safe(t_log* logger, const char* mensaje, ...); 



void crear_initial_file(const char *punto_montaje, int block_size);



// En main_storage_d.c - Agregar esta función auxiliar
int enviar_respuesta_segura(int socket, int respuesta, int query_id) {
    int bytes_enviados = send(socket, &respuesta, sizeof(int), MSG_NOSIGNAL);
    if (bytes_enviados <= 0) {
        log_error(logger, "##%d - Error enviando respuesta al Worker: %s", 
                 query_id, strerror(errno));
        return -1;
    }
    return 0;
}

// Función para inicializar estructuras críticas
/*void inicializar_estructuras_criticas(){
    // Inicializar blocks_hash_index si es NULL
    if (blocks_hash_index == NULL) {
        blocks_hash_index = dictionary_create();
        log_info(logger, "Inicializado blocks_hash_index en memoria");
    }
    
    // Verificar que las variables críticas estén inicializadas
    if (punto_montaje_global == NULL) {
        log_error(logger, "ERROR: punto_montaje_global es NULL");
    }
    
    if (bitmap_global == NULL) {
        log_error(logger, "ERROR: bitmap_global es NULL - esto causará segmentation fault");
    }
    
    if (block_size_global <= 0) {
        log_error(logger, "ERROR: block_size_global no tiene valor válido: %d", block_size_global);
    }
    
    // LOS MUTEX YA SE INICIALIZARON EN MAIN - NO INICIALIZARLOS DE NUEVO AQUÍ
    log_info(logger, "Estructuras críticas verificadas");
}*/


void limpiar_recursos() {
    log_debug(logger, "Limpiando recursos.");
    
    // Destruir mutex 
    //pthread_mutex_destroy(&mutex_bitmap);
    //pthread_mutex_destroy(&mutex_hash_index);

    if (bitmap_global) {
        bitmap_destruir(bitmap_global);
        bitmap_global = NULL;
    }
    
    if (blocks_hash_index) {
        dictionary_destroy_and_destroy_elements(blocks_hash_index, free);
        blocks_hash_index = NULL;
    }
    
    if (punto_montaje_global) {
        free(punto_montaje_global);
        punto_montaje_global = NULL;
    }
    
    if (config) {
        config_destroy(config);
        config = NULL;
    }
    
    if (logger) {
        log_destroy(logger);
        logger = NULL;
    }
    if (config_superblock) {
    config_destroy(config_superblock);
    config_superblock = NULL;
}
}

int main(int argc, char *argv[])
{   
    if (argc < 2) {
        printf("Uso: %s <archivo_config>\n", argv[0]);
        return EXIT_FAILURE;
    }

    logger = log_create("logger_storage.log", "Storage", 1, LOG_LEVEL_INFO);
    if (!logger) {
        printf("Error creando logger\n");
        return EXIT_FAILURE;
    }

    char ruta_config[PATH_MAX];  // Cambié 70 por PATH_MAX
    char *path_config = argv[1];
    sprintf(ruta_config, "/home/utnso/tp-2025-2c-NootNoot/storage/%s.config", path_config);
    

    config = config_create(ruta_config);
    if (!config) {
        log_error(logger, "No se pudo cargar archivo de configuracion: %s", ruta_config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Inicializando mutex
    pthread_mutex_init(&mutex_bitmap, NULL);
    pthread_mutex_init(&mutex_hash_index, NULL);
    pthread_mutex_init(&mutex_logs, NULL);

    //inicializar_estructuras_criticas
    char *puerto = config_get_string_value(config, "PUERTO_ESCUCHA");
    if (!puerto) {
        log_error(logger, "No se encontró PUERTO_ESCUCHA en la configuracion");
        limpiar_recursos();
        return EXIT_FAILURE;
    }

    consulta_fresh();

    //asignandoPathBlock(); //asignando a la variable global//lo ubico temporalmente en esta linea
    // xq necesita una asignacion q se hace recien en consulta_fresh, por ahora lo dejo aqui

    // VERIFICAR que las variables críticas se inicializaron
    if (bitmap_global == NULL) {
        log_error(logger, "CRÍTICO: bitmap_global no se inicializó - Saliendo");
        limpiar_recursos();
        return EXIT_FAILURE;
    }

    if (block_size_global <= 0) {
        log_error(logger, "CRÍTICO: block_size_global no tiene valor válido: %d - Saliendo", block_size_global);
        limpiar_recursos();
        return EXIT_FAILURE;
    }

    log_info(logger, "Storage inicializado correctamente - Block Size: %d", block_size_global);

    int server_fd = iniciar_servidor(puerto);
    if (server_fd == -1) {
        log_error(logger, "No se pudo iniciar el servidor en el puerto %s", puerto);
        limpiar_recursos();
        return EXIT_FAILURE;
    }

    log_info(logger, "Servidor listo para recibir al cliente en el puerto %s", puerto);
    iniciar_conexiones_worker(server_fd);

    limpiar_recursos();
    return EXIT_SUCCESS;
}

void crear_initial_file(const char *punto_montaje, int block_size)
{
    char *ruta_file = string_from_format("%s/files/initial_file", punto_montaje);
    char *ruta_tag = string_from_format("%s/files/initial_file/BASE", punto_montaje);
    char *ruta_logical = string_from_format("%s/files/initial_file/BASE/logical_blocks", punto_montaje);
    //int errno;

    mkdir(ruta_file, 0755);
    mkdir(ruta_tag, 0755);
    mkdir(ruta_logical, 0755);

    // metadata.config
    char *ruta_meta = string_from_format("%s/files/initial_file/BASE/metadata.config", punto_montaje);
    FILE *meta = fopen(ruta_meta, "w");
    if (meta)
    {
        fprintf(meta, "TAMAÑO=%d\nBLOCKS=[0]\nESTADO=WORK_IN_PROGRESS\n", block_size);
        fclose(meta);
    }
    free(ruta_meta);

    // HARD LINK (¡esto es clave!)
    char *ruta_hard = string_from_format("%s/files/initial_file/BASE/logical_blocks/000000.dat", punto_montaje);
    char *ruta_bloque_fisico = string_from_format("%s/physical_blocks/block0000.dat", punto_montaje);

    if (link(ruta_bloque_fisico, ruta_hard) == -1)
    {
        log_error(logger, "Falló hard link: %s", strerror(errno));
    }

    free(ruta_file);
    free(ruta_tag);
    free(ruta_logical);
    free(ruta_hard);
    free(ruta_bloque_fisico);
}

void iniciar_conexiones_worker(int socket_server)
{
    log_info(logger, "A la espera de clientes...");
    while (1)
    {
        int socket_cliente = esperar_cliente(socket_server);
        int *socket_para_hilo = malloc(sizeof(int));
        *socket_para_hilo = socket_cliente;

        t_workerStorage *worker_recibido = recibir_id_worker(socket_cliente);
        log_info(logger, "Se recibio el siguiente id_worker: %s", worker_recibido->id_worker);

        pthread_t hilo_conexiones;
        int verificador_hilo = pthread_create(&hilo_conexiones, NULL, atender_worker_storage, worker_recibido);

        if (verificador_hilo == 0)
        {
            log_info(logger, "El hilo se creo correctamente, estamos en el hilo que aitnede las conexiones!!.");
        }
        else
        {
            log_info(logger, "Oh! Ocurrio un error al momento de crear el hilo.");
        }
        pthread_detach(hilo_conexiones);
    }
}

t_workerStorage *recibir_id_worker(int fd_cliente)
{
    int result_ok = 0;
    int result_error = -1;
    t_workerStorage *paquete_worker = recibir_paquete_id(fd_cliente);

    if (paquete_worker == NULL)
    {
        log_error(logger, "Error al recibir handshake del WORKER");
        send(fd_cliente, &result_error, sizeof(int), 0);
        return NULL;
    }

    paquete_worker->socket_cliente = fd_cliente;
    
    char* ruta_super = string_from_format("%s/superblock.config", punto_montaje_global);
    config_superblock = config_create(ruta_super);
    free(ruta_super);


    char *super_block = config_get_string_value(config_superblock, "BLOCK_SIZE");

    int tam_super_block = atoi(super_block);

    t_paquete *paquete = crear_paquete(HANDSHAKE_WORKER);

    agregar_a_paquete(paquete, &tam_super_block, sizeof(int));
    agregar_a_paquete(paquete, &result_ok, sizeof(int));

    enviar_paquete(paquete, fd_cliente);
    eliminar_paquete(paquete);

    // falta agregar el condicional para ver si se recibio bien el handshake.
    // send(fd_cliente, &result_ok, sizeof(int), 0);
    return paquete_worker;
}

//VERSION MEJORADA
t_workerStorage* recibir_paquete_id(int socket_worker)
{
    int result_error = -1;

    t_paquete *paquete = malloc(sizeof(t_paquete));
    if (!paquete) return NULL;

    paquete->buffer = malloc(sizeof(t_buffer));
    if (!paquete->buffer) {
        free(paquete);
        return NULL;
    }

    int r1 = recv(socket_worker, &(paquete->codigo_operacion), sizeof(int), MSG_WAITALL);
    if (r1 <= 0) {
        free(paquete->buffer);
        free(paquete);
        return NULL;
    }

    int r2 = recv(socket_worker, &(paquete->buffer->size), sizeof(uint32_t), MSG_WAITALL);
    if (r2 <= 0) {
        free(paquete->buffer);
        free(paquete);
        return NULL;
    }

    paquete->buffer->stream = malloc(paquete->buffer->size);
    if (!paquete->buffer->stream) {
        free(paquete->buffer);
        free(paquete);
        return NULL;
    }

    int r3 = recv(socket_worker, paquete->buffer->stream, paquete->buffer->size, MSG_WAITALL);
    if (r3 <= 0) {
        free(paquete->buffer->stream);
        free(paquete->buffer);
        free(paquete);
        return NULL;
    }

    if (paquete->codigo_operacion != HANDSHAKE_WORKER) {
        log_error(logger, "Código de operación inválido");
        free(paquete->buffer->stream);
        free(paquete->buffer);
        free(paquete);
        send(socket_worker, &result_error, sizeof(int), 0);
        return NULL;
    }

    t_workerStorage *id_worker = paquete_deserializar_s(paquete->buffer);

    free(paquete->buffer->stream);
    free(paquete->buffer);
    free(paquete);

    return id_worker;
}


/*t_workerStorage *recibir_paquete_id(int socket_worker)
{
    t_paquete *paquete = malloc(sizeof(t_paquete));
    paquete->buffer = malloc(sizeof(t_buffer));
    int result_error = -1;
    // int result_ok = 0;

    //int errno;
     errno = recv(socket_worker, &(paquete->codigo_operacion), sizeof(int), 0); // esto se volvio a descomentar -- en revision si volverlo a comentar

    if (errno != 0)
    {
        log_info(logger, "El numero de errno recibido es: %d", errno);
    }

    errno = recv(socket_worker, &(paquete->buffer->size), sizeof(uint32_t), 0);
    paquete->buffer->stream = malloc(paquete->buffer->size);

    if (errno != 0)
    {
        log_info(logger, "El numero de errno recibido es: %d", errno);
    }

    errno = recv(socket_worker, paquete->buffer->stream, paquete->buffer->size, 0);

    if (errno != 0)
    {
        log_info(logger, "El numero de errno recibido es: %d", errno);
    }

   
    if (paquete->codigo_operacion != HANDSHAKE_WORKER)
    {
        log_error(logger, "Código de operación desconocido para recibir el identificador de CPU");
        send(socket_worker, &result_error, sizeof(int), 0);
        eliminar_paquete(paquete);
        return NULL;
    }

    // t_paths *path = paquete_deserializar(paquete->buffer);
    t_workerStorage *id_worker = paquete_deserializar_s(paquete->buffer);

    free(paquete->buffer->stream);
    free(paquete->buffer);
    free(paquete);

    return id_worker;
}*/

t_workerStorage *paquete_deserializar_s(t_buffer *buffer)
{
    t_workerStorage *worker = malloc(sizeof(t_workerStorage));

    void *stream = buffer->stream;

    memcpy(&(worker->len_modulo), stream, sizeof(int));
    stream += sizeof(int);

    worker->modulo = malloc(worker->len_modulo);
    memcpy(worker->modulo, stream, worker->len_modulo);
    stream += worker->len_modulo;

    // Deserializamos los campos que tenemos en el buffer
    memcpy(&(worker->len_id), stream, sizeof(int));
    stream += sizeof(int);

    worker->id_worker = malloc(worker->len_id);
    memcpy(worker->id_worker, stream, worker->len_id);
    stream += worker->len_id;

    memcpy(&(worker->query_id), stream, sizeof(int));

    //worker->modulo = NULL; // lo comentado de arriba, despues veo de borrarlo
    //worker->len_modulo = 0;

    return worker;
}


//FUNCION ATENDER WORKER STORAGE VERSION LIMPIA

void *atender_worker_storage(void *args)
{
    t_workerStorage *worker = (t_workerStorage *)args;
    int socket = worker->socket_cliente;
    int query_id = worker->query_id;

    log_info(logger, "##Se conecta el Worker %s", worker->id_worker);

    int respuesta = 0;

    while (1)
    {
        t_paquete *paquete = recibir_paquete(socket);
        if (paquete == NULL)
        {
            log_info(logger, "##Se desconecta el Worker %s", worker->id_worker);
            break;
        }

        // VERIFICACIÓN CRÍTICA: buffer y stream no pueden ser NULL
        if (paquete->buffer == NULL || paquete->buffer->stream == NULL) {
            log_error(logger, "##%d - Paquete inválido recibido", query_id);
            respuesta = -1;
            //send(socket, &respuesta, sizeof(int), 0);
            if (enviar_respuesta_segura(socket, respuesta, query_id) == -1) break;
            eliminar_paquete(paquete);
            continue;
        }

        int retardo_op = config_get_int_value(config, "RETARDO_OPERACION");
        usleep(1000*retardo_op);

        void* stream = paquete->buffer->stream;
        char* file = NULL;
        char* tag = NULL;

        // RESETEAR RESPUESTA PARA CADA OPERACIÓN
        respuesta = 0;

        switch (paquete->codigo_operacion)
        {
            case OP_CREATE:
                {
                    file = (char*)stream;
                    stream += (strlen(file) + 1);
                    tag = (char*)stream;
                    
                    respuesta = op_crear_file_tag(file, tag, query_id);
                    // LOG MEJORADO
                    if (respuesta == 0) {
                        log_info_safe(logger,"##%d - File Creado %s:%s", query_id, file, tag);
                    } else {
                        log_error_safe(logger, "##%d - Error creando File %s:%s", query_id, file, tag);
                    }
                    //send(socket, &respuesta, sizeof(int), 0);
                    if (enviar_respuesta_segura(socket, respuesta, query_id) == -1) break;
                    break;
                }
            case OP_TRUNCATE:
                {
                    file = (char*)stream;
                    stream += (strlen(file) + 1);
                    tag = (char*)stream;
                    stream += (strlen(tag) + 1);
                    
                    uint32_t nuevo_tamanio;
                    memcpy(&nuevo_tamanio, stream, sizeof(uint32_t));
                    
                    respuesta = op_truncar_file_tag(file, tag, nuevo_tamanio, query_id);
                    if (respuesta == 0) {
                       log_info_safe(logger, "##%d - File Truncado %s:%s - Tamaño: %u", query_id, file, tag, nuevo_tamanio);
                    } else {
                        log_error_safe(logger, "##%d - Error truncando File %s:%s", query_id, file, tag);
                    }
                    //send(socket, &respuesta, sizeof(int), 0);
                    if (enviar_respuesta_segura(socket, respuesta, query_id) == -1) break;
                    break;
                }
            case OP_STORAGE_WRITE:
                /////
                {
                    file = leer_string(&stream);
                    tag = leer_string(&stream);
                    uint32_t b = leer_uint32(&stream);

                    void* contenido = copiar_contenido_bloque(stream, query_id, socket, &respuesta);
                    if (!contenido) break;

                    respuesta = op_escribir_bloque(file, tag, b, contenido, query_id);
                    
                    free(contenido);

                    enviar_y_loggear(socket, respuesta, query_id, "WRITE", file, tag);
                    break;
                }
                ////
            case OP_STORAGE_READ:
                {
                    procesar_lectura(socket, stream, query_id);
                    break;
                }
                //////////////////////////////////////////////////////////////
                //////////////////////////////////////////////////////////////
                //                   MEJORA DEL CASO READ
                //////////////////////////////////////////////////////////////
                //////////////////////////////////////////////////////////////
                /*{
                    file = (char*)stream;
                    stream += (strlen(file) + 1);
                    tag = (char*)stream;
                    stream += (strlen(tag) + 1);
                    
                    uint32_t bloque_logico;
                    memcpy(&bloque_logico, stream, sizeof(uint32_t));
                    stream += sizeof(uint32_t);

                    void* contenido = op_leer_bloque(file, tag, bloque_logico, query_id);
                    
                    if(contenido != NULL) {
                        // ÉXITO: Enviar paquete con el contenido
                        t_paquete* paquete_respuesta = crear_paquete(OP_STORAGE_READ);
                        agregar_a_paquete(paquete_respuesta, contenido, block_size_global);
                        enviar_paquete(paquete_respuesta, socket);
                        destruir_paquete(paquete_respuesta);
                        free(contenido);
                        log_info(logger, "##%d - Bloque Lógico Leído %s:%s - Número de Bloque: %u", query_id, file, tag, bloque_logico);
                    } else {
                        // ERROR: Enviar paquete vacío con tamaño 0
                        log_error(logger, "##%d - Error leyendo bloque de %s:%s", query_id, file, tag);
                        
                        t_paquete* paquete_error = crear_paquete(OP_STORAGE_READ);
                        paquete_error->buffer->size = 0; // Buffer vacío
                        enviar_paquete(paquete_error, socket);
                        destruir_paquete(paquete_error);
                    }
                    break;
                }*/

                //////////////////////////////////////////////////////////////
                //////////////////////////////////////////////////////////////
                //////////////////////////////////////////////////////////////
                //////////////////////////////////////////////////////////////

            case OP_STORAGE_COMMIT:
                {                
                    file = (char*)stream;
                    stream += (strlen(file) + 1);
                    tag = (char*)stream;
                    
                    respuesta = op_commit_file_tag(file, tag, query_id);
                    if (respuesta == 0) {
                        log_info_safe(logger, "##%d - Commit de File:Tag %s:%s", query_id, file, tag);
                    } else {
                        log_error_safe(logger, "##%d - Error en commit de %s:%s", query_id, file, tag);
                    }
                    //send(socket, &respuesta, sizeof(int), 0);
                    if (enviar_respuesta_segura(socket, respuesta, query_id) == -1) break;
                    break;
                }

            case OP_STORAGE_DELETE:
                {
                    file = (char*)stream;
                    stream += (strlen(file) + 1);
                    tag = (char*)stream;
                    
                    respuesta = op_eliminar_tag(file, tag, query_id);
                    if (respuesta == 0) {
                        log_info_safe(logger, "##%d - Tag Eliminado %s:%s", query_id, file, tag);
                    } else {
                        log_error_safe(logger, "##%d - Error eliminando tag %s:%s", query_id, file, tag);
                    }
                    //send(socket, &respuesta, sizeof(int), 0);
                    if (enviar_respuesta_segura(socket, respuesta, query_id) == -1) break;
                    break;
                }
            case OP_STORAGE_TAG:
                {   
                    stream = paquete->buffer->stream;

                    // Deserializar parámetros
                    char* file_origen = (char*)stream;
                    stream += (strlen(file_origen) + 1);

                    char* tag_origen = (char*)stream;
                    stream += (strlen(tag_origen) + 1);

                    char* file_destino = (char*)stream;
                    stream += (strlen(file_destino) + 1);

                    char* tag_destino = (char*)stream;
                    
                    respuesta = op_crear_tag(file_origen, tag_origen, file_destino, tag_destino, query_id);
                    if (respuesta == 0) {
                        log_info_safe(logger, "##%d - Tag creado %s:%s", query_id, file_destino, tag_destino);
                    } else {
                        log_error_safe(logger, "##%d - Error creando tag %s:%s", query_id, file_destino, tag_destino);
                    }
                    //send(socket, &respuesta, sizeof(int), 0);
                    if (enviar_respuesta_segura(socket, respuesta, query_id) == -1) break;
                    // Los strings NO se liberan aquí - son parte del stream del paquete
                    break;
                }
                // En main_storage_d.c, dentro del switch de atender_worker_storage

            case OP_STORAGE_FLUSH:
                {
                    // Recuperar parámetros (aunque no hagamos mucho con ellos, hay que leer el stream para depurar si quieres)
                    file = (char*)stream;
                    stream += (strlen(file) + 1);
                    tag = (char*)stream;
                    
                    // El enunciado dice que FLUSH persiste cambios. 
                    // Como ya enviaste los bloques individuales con OP_STORAGE_WRITE, 
                    // aquí solo simulamos el retardo y confirmamos.
                    
                    log_info_safe(logger, "##%d - Solicitud de FLUSH para %s:%s", query_id, file, tag);
                    
                    // Simplemente respondemos OK (0)
                    respuesta = 0;
                    if (enviar_respuesta_segura(socket, respuesta, query_id) == -1) break;
                    break;
                }
            default:
                {
                    log_warning(logger, "##%d- Operación Desconocida: %d", query_id, paquete->codigo_operacion);
                    respuesta = -1;
                    //send(socket, &respuesta, sizeof(int), 0);
                    if (enviar_respuesta_segura(socket, respuesta, query_id) == -1) break;
                    break;
                }
        }
        
        eliminar_paquete(paquete);          
    };

    // Liberar recursos del worker
    if (worker->id_worker) free(worker->id_worker);
    if (worker->modulo) free(worker->modulo);
    free(worker);
    
    return NULL;  
};


////////////////////////////////////////////////////////////FUNCIONES DE USO PARA LA FUNCION ATENDER WORKER STORAGE
/////////////////////case OP_STORAGE_WRITE
static inline char* leer_string(void** stream) {
    char* s = (char*)(*stream);
    *stream += strlen(s) + 1;
    return s;
}

static inline uint32_t leer_uint32(void** stream) {
    uint32_t v;
    memcpy(&v, *stream, sizeof(uint32_t));
    *stream += sizeof(uint32_t);
    return v;
}

static inline void* copiar_contenido_bloque(void* stream, int query_id, int socket, int* respuesta_out) {
    void* contenido = malloc(block_size_global);
    if (!contenido) {
        log_error(logger, "##%d - WRITE: No se pudo alocar memoria", query_id);
        *respuesta_out = -1;
        enviar_respuesta_segura(socket, *respuesta_out, query_id);
        return NULL;
    }
    memcpy(contenido, stream, block_size_global);
    return contenido;
}

static inline void log_operacion(int query_id, const char* op, const char* file, const char* tag, int ok) {
    if (ok == 0)
        log_info_safe(logger, "##%d - %s OK %s:%s", query_id, op, file, tag);
    else
        log_error_safe(logger, "##%d - %s ERROR %s:%s", query_id, op, file, tag);
}

static inline void enviar_y_loggear(int socket, int respuesta, int query_id, const char* op, const char* file, const char* tag) {
    enviar_respuesta_segura(socket, respuesta, query_id);
    log_operacion(query_id, op, file, tag, respuesta);
}


//////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////
/////////////////////case OP_STORAGE_READ

static inline void log_operacion_read(int query_id, const char* file, const char* tag, uint32_t bloque_logico, int ok) {
    if (ok == 0)
        log_info_safe(logger, "##%d - READ OK %s:%s (bloque %u)", query_id, file, tag, bloque_logico);
    else
        log_error_safe(logger, "##%d - READ ERROR %s:%s (bloque %u)", query_id, file, tag, bloque_logico);
}



static inline void leer_parametros_read(void** stream, char** file, char** tag, uint32_t* bloque_logico) {
    *file = leer_string(stream);
    *tag  = leer_string(stream);

    memcpy(bloque_logico, *stream, sizeof(uint32_t));
    *stream += sizeof(uint32_t);
}

static inline void enviar_paquete_read_ok(int socket, void* contenido) {
    t_paquete* paquete = crear_paquete(OP_STORAGE_READ);
    agregar_a_paquete(paquete, contenido, block_size_global);
    enviar_paquete(paquete, socket);
    //destruir_paquete(paquete);
    eliminar_paquete(paquete);

}

static inline void enviar_paquete_read_error(int socket) {
    t_paquete* paquete = crear_paquete(OP_STORAGE_READ);
    paquete->buffer->size = 0;
    enviar_paquete(paquete, socket);
    //destruir_paquete(paquete);
    eliminar_paquete(paquete);

}

static inline void procesar_lectura(int socket, void* stream, int query_id) {
    char* file;
    char* tag;
    uint32_t bloque_logico;

    leer_parametros_read(&stream, &file, &tag, &bloque_logico);

    void* contenido = op_leer_bloque(file, tag, bloque_logico, query_id);

    if (contenido) {
        enviar_paquete_read_ok(socket, contenido);
        free(contenido);
        log_operacion_read(query_id, file, tag, bloque_logico, 0);
    } 
    else {
        enviar_paquete_read_error(socket);
        log_operacion_read(query_id, file, tag, bloque_logico, -1);
    }
}


//////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////


void consulta_fresh()
{
    char *punto_montaje = config_get_string_value(config, "PUNTO_MONTAJE");
    if (!punto_montaje) {
        log_error(logger, "PUNTO_MONTAJE no encontrado en config");
        return;
    }
    punto_montaje_global = strdup(punto_montaje); // guardamos para uso global
    if (!punto_montaje_global) {
        log_error(logger, "No se pudo duplicar string PUNTO_MONTAJE");
        return;
    }

    //inicializar_estructuras_criticas();

    char *fresh_start = config_get_string_value(config, "FRESH_START");

    switch (evaluar_valor(fresh_start))
    {
    case 1:  // FRESH_START = TRUE
    ////
    {
        log_info(logger, "FRESH_START=TRUE, inicializando filesystem desde cero");
        borrar_contenido_directorio(punto_montaje);

        // --- Crear estructura base ---
        char* ruta_files_dir = string_from_format("%s/files", punto_montaje);
        mkdir(ruta_files_dir, 0755);
        free(ruta_files_dir);

        char* ruta_pb_dir = string_from_format("%s/physical_blocks", punto_montaje);
        mkdir(ruta_pb_dir, 0755);
        free(ruta_pb_dir);

        // --- CREAR SUPERBLOCK.CONFIG SI NO EXISTE ---
        char *ruta_superblock = string_from_format("%s/superblock.config", punto_montaje);
        FILE *f_superblock = fopen(ruta_superblock, "r");
        if (!f_superblock) {
            // No existe, crearlo con valores por defecto
            f_superblock = fopen(ruta_superblock, "w");
            if (f_superblock) {
                fprintf(f_superblock, "FS_SIZE=4096\nBLOCK_SIZE=128\n");
                fclose(f_superblock);
                log_info(logger, "Creado superblock.config con valores por defecto");
            } else {
                log_error(logger, "No se pudo crear superblock.config");
                free(ruta_superblock);
                return;
            }
        } else {
            fclose(f_superblock);
        }

        // Leer superblock para obtener parámetros
        t_config *superblock = config_create(ruta_superblock);
        if (!superblock) {
            log_error(logger, "No se pudo cargar superblock.config");
            free(ruta_superblock);
            return;
        }

        int fs_size = config_get_int_value(superblock, "FS_SIZE");
        int block_size = config_get_int_value(superblock, "BLOCK_SIZE");
        block_size_global = block_size; //ASIGNAR GLOBAL
        int total_blocks = fs_size / block_size;
        config_destroy(superblock);
        free(ruta_superblock);  // Liberar la variable que declaraste al principio

       // Inicializar bitmap PRIMERO
        bitmap_global = bitmap_crear(punto_montaje_global, total_blocks);
        if (!bitmap_global) {
            log_error(logger, "Falló la creación del bitmap");
            return;
        }
        bitmap_ocupar(bitmap_global, 0); // bloque 0 ocupado

        // Inicializar blocks_hash_index
        blocks_hash_index = dictionary_create();

        // --- Crear blocks_hash_index.config (vacío) ---
        char *ruta_hash = string_from_format("%s/blocks_hash_index.config", punto_montaje);
        FILE *f_hash = fopen(ruta_hash, "w");
        if (f_hash)
            fclose(f_hash);
        free(ruta_hash);

        //bitmap_destruir(bm);<--modificado recien para no destruir el bitmap global
        
        // Crear bloques físicos
        if (physical_blocks_crear_todos(punto_montaje, fs_size, block_size) != 0)
        {
            log_error(logger, "Falló la creación de bloques físicos");
            return;
        }

        // Crear initial_file:BASE
        crear_initial_file(punto_montaje_global, block_size);
        break;
    }
    case 2:
    {
        log_info(logger, "FRESH_START=FALSE, manteniendo filesystem existente");

        // Cargar el bitmap desde archivo existente
        char* ruta_superblock = string_from_format("%s/superblock.config", punto_montaje);
        t_config* superblock = config_create(ruta_superblock);
        if (!superblock) {
            log_error(logger, "No se pudo cargar superblock.config");
            free(ruta_superblock);
        break;
        }
        
        //int fs_size = config_get_int_value(superblock, "FS_SIZE");
        //int block_size = config_get_int_value(superblock, "BLOCK_SIZE");
        
        int fs_size = config_get_int_value(superblock, "FS_SIZE");  //  nombre Cambiado
        int block_size = config_get_int_value(superblock, "BLOCK_SIZE");  // nombre Cambiado
        block_size_global = block_size; 
        //block_size_global = block_size; 
        int total_blocks = fs_size / block_size;  // nombre Cambiado
        //int total_blocks = fs_size / block_size;
        config_destroy(superblock);
        free(ruta_superblock);
        
        //config_destroy(superblock);
        //free(ruta_superblock);

        bitmap_global = bitmap_crear(punto_montaje, total_blocks);
        if (!bitmap_global) {
            log_error(logger, "No se pudo crear bitmap desde archivo existente");
        }

        // VERIFICACIÓN DE SEGURIDAD
        blocks_hash_index = cargar_blocks_hash_index(punto_montaje);
        if (blocks_hash_index == NULL) {
            log_error(logger, "ERROR: No se pudo cargar blocks_hash_index -cargar_blocks_hash_index retornó NULL - inicializando diccionario vacío");
            blocks_hash_index = dictionary_create();
        }

        break;    
    }
    default:
        log_warning(logger, "FRESH_START inválido. Use TRUE o FALSE.");
    break;
    }
}

int evaluar_valor(char *valor_string)
{
    if (strcmp(valor_string, "TRUE") == 0)
        return 1;
    if (strcmp(valor_string, "FALSE") == 0)
        return 2;
    else
    {
        printf("Ingresar el booleano correctamente TRUE o FALSE");
        return -1;
    }
}


void borrar_contenido_directorio(char *path){
    DIR *dir = opendir(path);
    struct dirent *entry;
    char filepath[512];

    if (dir == NULL)
    {
        log_error(logger, "No se pudo abrir el directorio establecido en el path");
        return;
    }
    while ((entry = readdir(dir)) != NULL)
    {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        if (strcmp(entry->d_name, "superblock.config") == 0)
            continue;

        snprintf(filepath, sizeof(filepath), "%s/%s", path, entry->d_name);

        if (entry->d_type == DT_REG)
        {
            if (remove(filepath) == 0){
                printf("Eliminado: %s\n", filepath);
            }else{
                perror("Error al eliminar");
            }
        }
        else if (entry->d_type == DT_DIR)
        {
            borrar_contenido_directorio(filepath);
            rmdir(filepath);
        }
    }
    closedir(dir);
}

static inline void log_info_safe(t_log* logger, const char* mensaje, ...) {
    pthread_mutex_lock(&mutex_logs);

    char buffer[1024];

    va_list args;
    va_start(args, mensaje);
    vsnprintf(buffer, sizeof(buffer), mensaje, args);
    va_end(args);

    log_info(logger, "%s", buffer);

    pthread_mutex_unlock(&mutex_logs);
}
static inline void log_error_safe(t_log* logger, const char* mensaje, ...) {
    pthread_mutex_lock(&mutex_logs);

    char buffer[1024];

    va_list args;
    va_start(args, mensaje);
    vsnprintf(buffer, sizeof(buffer), mensaje, args);
    va_end(args);

    log_error(logger, "%s", buffer);

    pthread_mutex_unlock(&mutex_logs);
}