#include "serializacion_envio.h"
#include "main_storage_d.h"
#include "physical_blocks.h"
#include "bitmap.h"
#include <errno.h>

char *punto_montaje_global = NULL;
int block_size_global = 0;

t_dictionary *blocks_hash_index = NULL;
t_bitmap *bitmap_global = NULL;


t_config *config = NULL;
t_log *logger = NULL;
t_config *config_superblock = NULL;

int main(int argc, char *argv[])
{

    blocks_hash_index = NULL;
    punto_montaje_global = NULL;
    bitmap_global = NULL;
    block_size_global = 0;
    config = NULL;
    logger = NULL;

    char ruta_config[100];
    char *path_config = argv[1];

    logger = log_create("logger_storage.log", "Storage", 1, LOG_LEVEL_INFO);
    sprintf(ruta_config, "/home/utnso/tp-2025-2c-NootNoot/storage/config/%s.config", path_config);
    config = config_create(ruta_config);

    int puerto = config_get_int_value(config, "PUERTO_ESCUCHA");

    int server_fd = iniciar_servidor(puerto);
    log_info(logger, "Servidor listo para recibir al cliente");

    consulta_fresh();

    iniciar_conexiones_worker(server_fd);
    limpiar_recursos();
    return EXIT_SUCCESS;
}

void inicializar_fs_fresh(const char *punto_montaje)
{
    char *ruta_superblock = string_from_format("%s/superblock.config", punto_montaje);
    t_config *superblock = config_create(ruta_superblock);
    int fs_size = config_get_int_value(superblock, "FS_SIZE");
    int block_size = config_get_int_value(superblock, "BLOCK_SIZE");
    int total_blocks = fs_size / block_size;
    config_destroy(superblock);
    free(ruta_superblock);

    // Crear directorios base
    char *ruta_files = string_from_format("%s/files", punto_montaje);
    mkdir(ruta_files, 0755);
    free(ruta_files);

    // Crear blocks_hash_index.config (vacío)
    char *ruta_hash = string_from_format("%s/blocks_hash_index.config", punto_montaje);
    FILE *f_hash = fopen(ruta_hash, "w");
    if (f_hash)
        fclose(f_hash);
    free(ruta_hash);

    // Usar tus módulos existentes
    t_bitmap *bm = bitmap_crear(punto_montaje, total_blocks);
    if (!bm)
    {
        log_error(logger, "Falló la creación del bitmap");
        return;
    }
    bitmap_ocupar(bm, 0); // bloque 0 ocupado por initial_file:BASE

    bitmap_destruir(bm);

    // Crear bloques físicos con tu módulo
    if (physical_blocks_crear_todos(punto_montaje, fs_size, block_size) != 0)
    {
        log_error(logger, "Falló la creación de bloques físicos");
        return;
    }

    // Crear initial_file:BASE con hard link
    crear_initial_file(punto_montaje, block_size);

    return;
}

void crear_initial_file(const char *punto_montaje, int block_size)
{
    char *ruta_file = string_from_format("%s/files/initial_file", punto_montaje);
    char *ruta_tag = string_from_format("%s/files/initial_file/BASE", punto_montaje);
    char *ruta_logical = string_from_format("%s/files/initial_file/BASE/logical_blocks", punto_montaje);
    int errno;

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

        t_workerStorage *worker_recibido = recibir_id_worker(socket_cliente);
        log_info(logger, "Se recibio el siguiente id_worker: %s", worker_recibido->id_worker);

        pthread_t hilo_conexiones;
        pthread_create(&hilo_conexiones, NULL, atender_worker_storage, worker_recibido);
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

    // punto de montaje dinámico en lugar de path hardcodeado
    char *ruta_superblock = string_from_format("%s/superblock.config", punto_montaje_global);
    config_superblock = config_create(ruta_superblock);
    free(ruta_superblock); // Libero string de la ruta

    if (!config_superblock)
    {
        log_error(logger, "Error al leer superblock.config para handshake");
        // Podrías decidir abortar o enviar error, pero seguimos lógica original
    }

    // Si config_superblock es NULL esto fallará (segfault), pero asumo que existe
    char *super_block = config_get_string_value(config_superblock, "BLOCK_SIZE");

    int tam_super_block = atoi(super_block);

    t_paquete *paquete = crear_paquete(HANDSHAKE_WORKER);

    agregar_a_paquete(paquete, &tam_super_block, sizeof(int));
    agregar_a_paquete(paquete, &result_ok, sizeof(int));

    enviar_paquete(paquete, fd_cliente);
    eliminar_paquete(paquete);

    if (config_superblock)
    {
        config_destroy(config_superblock);
        config_superblock = NULL;
    }

    // falta agregar el condicional para ver si se recibio bien el handshake.
    // send(fd_cliente, &result_ok, sizeof(int), 0);
    return paquete_worker;
}

t_workerStorage *recibir_paquete_id(int socket_worker)
{
    t_paquete *paquete = malloc(sizeof(t_paquete));
    paquete->buffer = malloc(sizeof(t_buffer));
    int result_error = -1;
    // int result_ok = 0;

    int errno;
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

    if (paquete == NULL)
    {
        log_error(logger, "Error al recibir handshake de WORKER");
        send(socket_worker, &result_error, sizeof(int), 0);
        return NULL;
    }
    if (paquete->codigo_operacion != HANDSHAKE_WORKER)
    {
        log_error(logger, "Código de operación desconocido para recibir el identificador de WORKER");
        send(socket_worker, &result_error, sizeof(int), 0);
        eliminar_paquete(paquete);
        return NULL;
    }

    t_workerStorage *id_worker = paquete_deserializar_s(paquete->buffer);

    free(paquete->buffer->stream);
    free(paquete->buffer);
    free(paquete);

    return id_worker;
}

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

    // worker->modulo = NULL; // lo comentado de arriba, despues veo de borrarlo
    // worker->len_modulo = 0;

    return worker;
}

// FUNCION ATENDER WORKER STORAGE VERSION LIMPIA

void *atender_worker_storage(void *args)
{
    t_workerStorage *worker = (t_workerStorage *)args;
    int socket = worker->socket_cliente;

    log_info(logger, "##Se conecta el Worker %s", worker->id_worker);

    while (1)
    {
        t_paquete *paquete = recibir_paquete(socket);
        if (!paquete)
        {
            log_info(logger, "##Se desconecta el Worker %s", worker->id_worker);
            break;
        }

        if (!paquete->buffer || !paquete->buffer->stream)
        {
            log_error(logger, "##Paquete inválido recibido");
            eliminar_paquete(paquete);
            continue;
        }

        int retardo_op = config_get_int_value(config, "RETARDO_OPERACION");
        usleep(1000 * retardo_op);
        void *stream = paquete->buffer->stream;

        int query_id;
        memcpy(&query_id, stream, sizeof(int));
        stream += sizeof(int);

        char *file = NULL;
        char *tag = NULL;

        int respuesta = 0;

        switch (paquete->codigo_operacion)
        {
        case OP_CREATE:
            file = (char *)stream;
            stream += strlen(file) + 1;

            tag = (char *)stream;

            respuesta = op_crear_file_tag(file, tag, query_id);
            send(socket, &respuesta, sizeof(int), 0);
            break;

        case OP_TRUNCATE:
        {
            file = (char *)stream;
            stream += strlen(file) + 1;

            tag = (char *)stream;
            stream += strlen(tag) + 1;

            uint32_t nuevo_tamanio;
            memcpy(&nuevo_tamanio, stream, sizeof(uint32_t));

            respuesta = op_truncar_file_tag(file, tag, nuevo_tamanio, query_id);
            send(socket, &respuesta, sizeof(int), 0);
            break;
        }

        case OP_STORAGE_WRITE:
        {
            file = (char *)stream;
            stream += strlen(file) + 1;

            tag = (char *)stream;
            stream += strlen(tag) + 1;

            uint32_t bloque_logico;
            memcpy(&bloque_logico, stream, sizeof(uint32_t));
            stream += sizeof(uint32_t);

            void *contenido = malloc(block_size_global);
            memcpy(contenido, stream, block_size_global);

            respuesta = op_escribir_bloque(file, tag, bloque_logico, contenido, query_id);
            free(contenido);

            send(socket, &respuesta, sizeof(int), 0);
            break;
        }

        case OP_STORAGE_READ:
        {
            file = (char *)stream;
            stream += strlen(file) + 1;

            tag = (char *)stream;
            stream += strlen(tag) + 1;

            uint32_t bloque_logico;
            memcpy(&bloque_logico, stream, sizeof(uint32_t));

            void *contenido = op_leer_bloque(file, tag, bloque_logico, query_id);

            if (contenido)
            {
                t_paquete *resp = crear_paquete(OP_STORAGE_READ);
                agregar_a_paquete(resp, contenido, block_size_global);
                enviar_paquete(resp, socket);
                destruir_paquete(resp);
                free(contenido);
            }
            else
            {
                respuesta = -1;
                send(socket, &respuesta, sizeof(int), 0);
            }
            break;
        }

        case OP_STORAGE_COMMIT:
        {
            file = (char *)stream;
            stream += strlen(file) + 1;

            tag = (char *)stream;

            respuesta = op_commit_file_tag(file, tag, query_id);
            send(socket, &respuesta, sizeof(int), 0);
            break;
        }

        case OP_STORAGE_DELETE:
            file = (char *)stream;
            stream += strlen(file) + 1;

            tag = (char *)stream;

            respuesta = op_eliminar_tag(file, tag, query_id);
            send(socket, &respuesta, sizeof(int), 0);
            break;

        case OP_STORAGE_TAG:
        {
            char *file_src = (char *)stream;
            stream += strlen(file_src) + 1;

            char *tag_src = (char *)stream;
            stream += strlen(tag_src) + 1;

            char *file_dst = (char *)stream;
            stream += strlen(file_dst) + 1;

            char *tag_dst = (char *)stream;

            respuesta = op_crear_tag(file_src, tag_src, file_dst, tag_dst, query_id);
            send(socket, &respuesta, sizeof(int), 0);
            break;
        }

        default:
            log_warning(logger, "##%d - Operación desconocida: %d", query_id, paquete->codigo_operacion);
            break;
        }

        eliminar_paquete(paquete);
    }

    free(worker->id_worker);
    free(worker->modulo);
    free(worker);
    return NULL;
}

void consulta_fresh()
{
    char *punto_montaje = config_get_string_value(config, "PUNTO_MONTAJE");
    punto_montaje_global = strdup(punto_montaje); // guardamos para uso global

    char *fresh_start = config_get_string_value(config, "FRESH_START");

    switch (evaluar_valor(fresh_start))
    {
    case 1:
        {
            log_info(logger, "FRESH_START=TRUE, inicializando filesystem desde cero");
            borrar_contenido_directorio(punto_montaje);

            // --- estructura base ---
            char *ruta_files_dir = string_from_format("%s/files", punto_montaje);
            mkdir(ruta_files_dir, 0755);
            free(ruta_files_dir);
            char *ruta_pb_dir = string_from_format("%s/physical_blocks", punto_montaje);
            mkdir(ruta_pb_dir, 0755);
            free(ruta_pb_dir);

            // --- CREAR SUPERBLOCK.CONFIG SI NO EXISTE ---
            char *ruta_superblock = string_from_format("%s/superblock.config", punto_montaje);
            FILE *f_superblock = fopen(ruta_superblock, "r");
            if (!f_superblock)
            {
                // No existe, crearlo con valores por defecto
                f_superblock = fopen(ruta_superblock, "w");
                if (f_superblock)
                {
                    fprintf(f_superblock, "FS_SIZE=4096\nBLOCK_SIZE=128\n");
                    fclose(f_superblock);
                    log_info(logger, "Creado superblock.config con valores por defecto");
                }
                else
                {
                    log_error(logger, "No se pudo crear superblock.config");
                    free(ruta_superblock);
                    return;
                }
            }
            else
            {
                fclose(f_superblock);
            }

            // --- Crear blocks_hash_index.config (vacío) ---
            char *ruta_hash = string_from_format("%s/blocks_hash_index.config", punto_montaje);
            FILE *f_hash = fopen(ruta_hash, "w");
            if (f_hash)
                fclose(f_hash);
            free(ruta_hash);

            // --- Inicializar índice en memoria (vacío) ---
            blocks_hash_index = dictionary_create();

            // --- Leer superblock ---
            t_config *superblock = config_create(ruta_superblock);
            if (!superblock)
            {
                log_error(logger, "No se pudo cargar superblock.config incluso después de crearlo");
                free(ruta_superblock);
                return;
            }
            int fs_size = config_get_int_value(superblock, "FS_SIZE");
            int block_size = config_get_int_value(superblock, "BLOCK_SIZE");
            int total_blocks = fs_size / block_size;
            config_destroy(superblock);
            free(ruta_superblock); // Liberar la variable que declaraste al principio

            // --- Inicializar submódulos existentes ---
            t_bitmap *bm = bitmap_crear(punto_montaje, total_blocks);
            if (!bm)
            {
                log_error(logger, "Falló la creación del bitmap");
                return;
            }
            bitmap_ocupar(bm, 0); // bloque 0 ocupado por initial_file:BASE

            //---IMPORTANTE ESTO HAY QUE REFACTORIZARLO---//
            // hago esto solo momentaneamente para que funcione globalmente
            block_size_global = block_size;
            bitmap_global = bm;
            //-------------------------------------------//

            // bitmap_destruir(bm);<--modificado recien para no destruir el bitmap global

            if (physical_blocks_crear_todos(punto_montaje, fs_size, block_size) != 0)
            {
                log_error(logger, "Falló la creación de bloques físicos");
                return;
            }

            // --- Crear initial_file:BASE con HARD LINK ---
            char *ruta_file = string_from_format("%s/files/initial_file", punto_montaje);
            char *ruta_tag = string_from_format("%s/files/initial_file/BASE", punto_montaje);
            char *ruta_logical = string_from_format("%s/files/initial_file/BASE/logical_blocks", punto_montaje);
            mkdir(ruta_file, 0755);
            mkdir(ruta_tag, 0755);
            mkdir(ruta_logical, 0755);

            char *ruta_meta = string_from_format("%s/files/initial_file/BASE/metadata.config", punto_montaje);
            FILE *meta = fopen(ruta_meta, "w");
            if (meta)
            {
                fprintf(meta, "TAMAÑO=%d\nBLOCKS=[0]\nESTADO=WORK_IN_PROGRESS\n", block_size);
                fclose(meta);
            }
            free(ruta_meta);

            char *ruta_hard = string_from_format("%s/files/initial_file/BASE/logical_blocks/000000.dat", punto_montaje);
            char *ruta_bloque_fisico = string_from_format("%s/physical_blocks/block0000.dat", punto_montaje);
            if (link(ruta_bloque_fisico, ruta_hard) == -1)
            {
                log_error(logger, "Falló hard link para initial_file:BASE - %s", strerror(errno));
            }
            free(ruta_file);
            free(ruta_tag);
            free(ruta_logical);
            free(ruta_hard);
            free(ruta_bloque_fisico);

            break;
        }
    case 2:
        log_info(logger, "FRESH_START=FALSE, manteniendo filesystem existente");
        blocks_hash_index = cargar_blocks_hash_index(punto_montaje);
        // Cargar índice desde archivo
        // blocks_hash_index = cargar_blocks_hash_index(punto_montaje);
        // También cargar el bitmap desde archivo existente

        // VERIFICACIÓN DE SEGURIDAD
        if (blocks_hash_index == NULL)
        {
            log_error(logger, "ERROR: cargar_blocks_hash_index retornó NULL - inicializando diccionario vacío");
            blocks_hash_index = dictionary_create();
        }

        // Cargar el bitmap desde archivo existente
        char *ruta_superblock = string_from_format("%s/superblock.config", punto_montaje);

        t_config *superblock = config_create(ruta_superblock);
        int fs_size = config_get_int_value(superblock, "FS_SIZE");
        int block_size = config_get_int_value(superblock, "BLOCK_SIZE");
        int total_blocks = fs_size / block_size;
        config_destroy(superblock);
        free(ruta_superblock);

        //---IMPORTANTE ESTO HAY QUE REFACTORIZARLO---//
        // hago esto solo momentaneamente para que funcione globalmente
        block_size_global = block_size;
        //-------------------------------------------//

        bitmap_global = bitmap_crear(punto_montaje, total_blocks);
        break;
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

void borrar_contenido_directorio(char *path)
{
    DIR *dir = opendir(path);
    struct dirent *entry;
    char filepath[512];

    if (dir == NULL)
    {
        log_error(logger, "No se pudo abrir el directorio establecido en el path: %s", path);
        return;
    }

    while ((entry = readdir(dir)) != NULL)
    {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        // No borrar la config del superbloque
        if (strcmp(entry->d_name, "superblock.config") == 0)
            continue;

        snprintf(filepath, sizeof(filepath), "%s/%s", path, entry->d_name);

        if (entry->d_type == DT_REG)
        {
            // Intentamos borrar. Si falla, logueamos el error. Si sale bien, silencio absoluto.
            if (remove(filepath) != 0) {
                log_error(logger, "Error al eliminar archivo %s: %s", filepath, strerror(errno));
            }
            // Se eliminó el printf("Eliminado: %s\n", filepath);
        }
        else if (entry->d_type == DT_DIR)
        {
            borrar_contenido_directorio(filepath);
            if (rmdir(filepath) != 0) {
                log_error(logger, "Error al eliminar directorio %s: %s", filepath, strerror(errno));
            }
        }
    }
    closedir(dir);
}

void limpiar_recursos()
{
    log_debug(logger, "Limpiando recursos.");

    if (bitmap_global)
    {
        bitmap_destruir(bitmap_global);
        bitmap_global = NULL;
    }

    if (blocks_hash_index)
    {
        dictionary_destroy_and_destroy_elements(blocks_hash_index, free);
        blocks_hash_index = NULL;
    }

    if (punto_montaje_global)
    {
        free(punto_montaje_global);
        punto_montaje_global = NULL;
    }

    if (config)
    {
        config_destroy(config);
        config = NULL;
    }

    if (logger)
    {
        log_destroy(logger);
        logger = NULL;
    }
}