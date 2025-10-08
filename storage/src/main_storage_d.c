#include <main_storage_d.h>

t_log *logger;
t_config *config;
t_config *config_superblock;

int main(int argc, char *argv[])
{
    char ruta_config[50];
    char *path_config = argv[1];

    logger = log_create("logger_storage.log", "Storage", 1, LOG_LEVEL_INFO);
    sprintf(ruta_config, "/home/utnso/tp-2025-2c-NootNoot/storage/%s.config", path_config);
    config = config_create(ruta_config);

    char *puerto = config_get_string_value(config, "PUERTO_ESCUCHA");

    int server_fd = iniciar_servidor(puerto);
    log_info(logger, "Servidor listo para recibir al cliente");

    consulta_fresh();

    iniciar_conexiones_worker(server_fd);

    //int cliente_fd = esperar_cliente(server_fd); vuela porque se coloca en el while(1) de iniciar_conexiones_worker

    while (1)
    {
        int cod_op = recibir_operacion(cliente_fd);
        switch (cod_op)
        {
        case MENSAJE:
            recibir_mensaje(cliente_fd);
            break;
        case -1:
            log_error(logger, "el cliente se desconecto. Terminando servidor");
            return EXIT_FAILURE;
        default:
            log_warning(logger, "Operacion desconocida. No quieras meter la pata");
            break;
        }
    }
    return EXIT_SUCCESS;
}

void iniciar_conexiones_worker(int socket_server)
{
    while (1)
	{
		int socket_cliente = esperar_cliente(socket_server);
		int *socket_para_hilo = malloc(sizeof(int));
		*socket_para_hilo = socket_cliente;

        t_worker* worker_recibido = recibir_id_worker(socket_cliente);

		pthread_t hilo_conexiones;
		int verificador_hilo = pthread_create(&hilo_conexiones, NULL, atender_worker_storage, worker_recibido);
		pthread_detach(hilo_conexiones);

		if (verificador_hilo == 0)
		{
			log_info(logger, "El hilo se creo correctamente, estamos en el hilo que aitnede las conexiones!!.");
		}
		else
		{
			log_info(logger, "Oh! Ocurrio un error al momento de crear el hilo.");
		}
	}
}

t_worker* recibir_id_worker(int fd_cliente)
{
    int result_ok = 0;
	int result_error = -1;
	t_worker* paquete_worker = recibir_paquete_id(fd_cliente);
	paquete_worker->socket_cliente = fd_cliente;

    if(paquete_worker == NULL)
    {
        log_error(logger, "Error al recibir handshake del WORKER");
		send(fd_cliente, &result_error, sizeof(int), 0);
		return NULL;
    }
    config_superblock = config_create("/home/utnso/storage/superblock.config");
    char* tam_super_block = config_get_string_value(config_superblock, "BLOCK_SIZE");

    t_paquete paquete = malloc(sizeof(t_paquete));

    agregar_a_paquete(paquete, &tam_super_block, strlen(tam_super_block) + 1);
    agregar_a_paquete(paquete, &result_ok, sizeof(int));

    enviar_paquete(paquete, fd_cliente);

    //falta agregar el condicional para ver si se recibio bien el handshake.
    //send(fd_cliente, &result_ok, sizeof(int), 0);
	return paquete_worker;
}

void atender_worker_storage(void *args)
{
    t_worker* worker = (t_worker*)args;
    atender_worker_individual(worker);
}

void atender_worker_individual(t_worker worker_r)
{

}


void consulta_fresh()
{
    char *punto_montaje = config_get_string_value(config, "PUNTO_MONTAJE");
    char *fresh_start = config_get_string_value(config, "FRESH_START");

    switch (evaluar_valor(fresh_start))
    {
    case 1:
        log_info(logger, "FRESH_START = TRUE, eliminando todo excepto el archivo de configuración y creando solo superblock.config");
        borrar_contenido_directorio(punto_montaje);
        crear_contenido_directorio_nuevo();
        break;
    case 2:
        log_info(logger, "FREE_START = FALSE, MANTENGO LOS ARCHIVOS...");
    default:
        log_warning(logger, "No se pudo evaluar el valor del FRESH_START");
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
        return -1;
}

void crear_contenido_directorio_nuevo()
{
    // Crear estructura de directorios
    mkdir("/home/utnso/storage/physical_blocks", 0755);
    mkdir("/home/utnso/storage/files", 0755);

    // Crear archivos
    FILE *bitmap = fopen("/home/utnso/storage/bitmap.bin", "w");
    FILE *hash = fopen("/home/utnso/storage/block_hash_index.config", "w");

    if (bitmap == NULL || hash == NULL)
    {
        log_error(logger, "No se pudieron crear los archivos bitmap o hash");
    }

    printf("Estructuras creadas por default.\n");
}

void borrar_contenido_directorio(char *path)
{
    DIR *dir = opendir(path);
    struct dirent *entry;
    char filepath[512];

    if (dir == NULL)
    {
        log_error(logger, "No se pudo abrir el directorio establecido en el path");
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
            if (remove(filepath) == 0)
                printf("Eliminado: %s\n", filepath);
            else
                perror("Error al eliminar");
        }
        else if (entry->d_type == DT_DIR)
        {
            borrar_contenido_directorio(filepath);
            rmdir(filepath);
        }
    }
    closedir(dir);
}
/*
void iterator(char* value) {
    log_info(logger,"%s", value);
}
*/