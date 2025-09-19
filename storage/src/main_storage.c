#include<main_storage.h>

t_log* logger;
t_config* config;


void* manejar_cliente(void* arg);

int main(int argc, char* argv[]) 
{
    logger = log_create("logger_storage.log", "Storage", 1, LOG_LEVEL_INFO);
	config = config_create("ejemplo_storage.config");
    if (config == NULL) {
    	log_error(logger, "No se pudo abrir el archivo de configuración");
    	return EXIT_FAILURE;
	}
	char* puerto = config_get_string_value(config, "PUERTO_ESCUCHA");
    int server_fd = iniciar_servidor(puerto);

	log_info(logger, "Servidor listo para recibir al cliente");

	while (1) {
        int cliente_fd = esperar_cliente(server_fd);
        if (cliente_fd != -1) {
            pthread_t hilo;
            int* arg = malloc(sizeof(int));
            *arg = cliente_fd;

            pthread_create(&hilo, NULL, manejar_cliente, arg);
            pthread_detach(hilo);

            log_info(logger, "Nuevo cliente conectado");
        }
    }

	return EXIT_SUCCESS;
}
/*
void iterator(char* value) {
	log_info(logger,"%s", value);
}
*/

void* manejar_cliente(void* arg) {
    int cliente_fd = *(int*)arg;
    free(arg); // liberar la memoria reservada en main

    while (1) {
        int cod_op = recibir_operacion(cliente_fd);
        switch (cod_op) {
        case MENSAJE:
            recibir_mensaje(cliente_fd);
            break;
        case -1:
            log_error(logger, "El cliente se desconectó. Terminando hilo.");
            close(cliente_fd);
            return NULL;
        default:
            log_warning(logger, "Operación desconocida");
            break;
        }
    }
}


/*
COMO ESTABA ANTES DE MODIFICARLO:
int main(int argc, char* argv[]) 
{
    logger = log_create("logger_storage.log", "Storage", 1, LOG_LEVEL_INFO);
	config = config_create("config/ejemplo_storage.config");
    
	char* puerto = config_get_string_value(config, "PUERTO_ESCUCHA");
    int server_fd = iniciar_servidor(puerto);

	log_info(logger, "Servidor listo para recibir al cliente");

	//int cliente_fd = esperar_cliente(server_fd);

	while (1) {
		int cod_op = recibir_operacion(cliente_fd);
		switch (cod_op) {
		case MENSAJE:
			recibir_mensaje(cliente_fd);
			break;
		case -1:
			log_error(logger, "el cliente se desconecto. Terminando servidor");
			return EXIT_FAILURE;
		default:
			log_warning(logger,"Operacion desconocida. No quieras meter la pata");
			break;
		}
	}
	return EXIT_SUCCESS;
}

*/