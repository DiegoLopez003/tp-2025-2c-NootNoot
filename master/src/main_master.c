#include "main_master.h"

t_log *logger;
t_config *config;
t_list *workers_conectados;
t_list *cola_querys_ready;

int contador_workers_libres = 0;
int contador_workers = 0;

int main(int argc, char *argv[])
{
	char ruta_config[70];
	char *path_config = argv[1];

	logger = log_create("/home/utnso/tp-2025-2c-NootNoot/master/logger_master.log", "master", 1, LOG_LEVEL_INFO);
	// logger = log_create("logger_master.log", "master", 1, LOG_LEVEL_INFO);
	sprintf(ruta_config, "/home/utnso/tp-2025-2c-NootNoot/master/%s.config", path_config);
	config = config_create(ruta_config);

	char *puerto = config_get_string_value(config, "PUERTO_ESCUCHA");

	int socket_server = iniciar_servidor(puerto);
	inicializar_estructuras();
	iniciar_conexiones(socket_server);
	planificador_corto_plazo();

	return EXIT_SUCCESS;
}

void iniciar_conexiones(int socket_server)
{
	while (1)
	{
		int socket_cliente = esperar_cliente(socket_server);

		t_handshakeMaster *paquete_handshake = recibir_paquete_handshake(socket_cliente);

		log_info(logger, "El tipo de cliente recibido es: %s", paquete_handshake->modulo);
		// log_info(logger, "El id recibio es: %s", paquete_handshake->id_worker);
		// int *socket_para_hilo = malloc(sizeof(int));
		//*socket_para_hilo = socket_cliente;

		t_worker_conectada *worker = malloc(sizeof(t_worker_conectada));
		worker->id_cpu = atoi(paquete_handshake->id_worker);
		worker->libre = true;
		worker->cerrada = false;
		worker->socket_cliente = socket_cliente;

		list_add(workers_conectados, worker);
		contador_workers_libres++;
		contador_workers++;

		log_info(logger, "## Se conecta el Worker %d - Cantidad total de Workers: %d", worker->id_cpu, contador_workers);

		int *socket_para_hilo = malloc(sizeof(int));
		*socket_para_hilo = socket_cliente;

		list_add(workers_conectados, worker);

		pthread_t hilo_cliente;

		if (strcmp(paquete_handshake->modulo, "WORKER") == 0)
		{
			pthread_create(&hilo_cliente, NULL, atender_worker, worker);
			log_info(logger, "Se crea el hilo para atender workers");
		}
		else if (strcmp(paquete_handshake->modulo, "QUERY_CONTROL") == 0)
		{
			pthread_create(&hilo_cliente, NULL, atender_querys, socket_para_hilo);
			log_info(logger, "Se crea el hilo para atender querys");
		}
		pthread_detach(hilo_cliente);
	}
}

void *atender_querys(void *socket_server)
{
	int socket_server_deHilo = *(int *)socket_server;
	free(socket_server);

	int cod_op = recibir_operacion(socket_server_deHilo);
	switch (cod_op)
	{
	case MENSAJE_MASTER:
		t_paths *path_recibido = recibir_paquete_query(socket_server_deHilo);
		log_info(logger, "Se recibió ruta de query: %s", path_recibido->path_query);
		log_info(logger, "Se recibió prioridad: %d", path_recibido->prioridad);
		t_propQuery *query = crear_query_para_ready(path_recibido->path_query);
		log_info(logger, "## Se conecta un Query Control para ejecutar la Query %s con prioridad %d - Id asignado: %d. Nivel multiprocesamiento %d", query->path_query, query->prioridad, query->id_query, contador_workers);
		list_add(cola_querys_ready, query);

		break;
	case -1:
		log_error(logger, "el cliente se desconecto. Terminando servidor");
		return EXIT_FAILURE;
	default:
		log_warning(logger, "Operacion desconocida. No quieras meter la pata");
		break;
	}
	return NULL;
}

void *atender_worker(void *args)
{
	t_worker_conectada *worker = (t_worker_conectada *)args;

	int fd_cliente = worker->socket_cliente;

	while (1)
	{
		t_paquete *paquete = recibir_paquete(fd_cliente);

		switch (paquete->codigo_operacion)
		{
		case INSTR_READ:
			log_info(logger, "Se recibio algo de lecturas del worker...");
			break;
		default:
			log_warning(logger, "Código de operación desconocido para dispatch: %d", paquete->codigo_operacion);
			break;
		}
		eliminar_paquete(paquete);
	}
}

/*
void *atender_worker(void *socket_server)
{
	int socket_server_deHilo = *(int *)socket_server;
	free(socket_server);
	while (1)
	{
		int cod_op = recibir_operacion(socket_server_deHilo);
		switch (cod_op)
		{
		case MENSAJE:
			recibir_mensaje(socket_server_deHilo);
		case ID_WORKER:
			t_worker_conectada *worker_conectada = malloc(sizeof(t_worker_conectada));
			// worker_conectada->id_cpu = recibir_id_worker(socket_server_deHilo);
			worker_conectada->libre = true;
			contador_workers++;
			log_info(logger, "## Se conecta el Worker %d - Cantidad total de Workers: %d", worker_conectada->id_cpu, contador_worker);
			list_add(workers_conectados, worker_conectada);
			break;
		case -1:
			log_error(logger, "el cliente se desconecto. Terminando servidor");
			return EXIT_FAILURE;
		default:
			log_warning(logger, "Operacion desconocida. No quieras meter la pata");
			break;
		}
	}
	return NULL;
}

*/

void inicializar_estructuras()
{
	workers_conectados = list_create();
	cola_querys_ready = list_create();
}