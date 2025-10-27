#include "main_master.h"

t_log *logger;
t_config *config;
t_list *workers_conectados;
t_list *cola_querys_ready;
t_list *querys_exec;

int contador_workers_libres = 0;
int contador_workers = 0;

sem_t sem_inicio_planificacion;
sem_t sem_hay_querys;
sem_t sem_hay_workers;
sem_t avanzar;

sem_t mutex_workers;
sem_t mutex_querys;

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
	int *socketParaHilo = malloc(sizeof(int));
	*socketParaHilo = socket_server;

	log_info(logger, "[MAIN_MASTER] Iniciando conexiones...");
	pthread_t conexiones;
	pthread_create(&conexiones, NULL, iniciar_conexiones, socketParaHilo);
	pthread_detach(conexiones);

	inicializar_estructuras();

	sem_init(&sem_inicio_planificacion, 0, 0);
	sem_init(&avanzar, 0, 0);

	log_info(logger, "[MAIN_MASTER] Iniciando estructuras necesarias...");
	iniciar_planificador_corto_plazo();

	sem_post(&sem_inicio_planificacion);
	sem_wait(&avanzar);

	return EXIT_SUCCESS;
}

void *iniciar_conexiones(void *socket_server)
{

	int socketServerDeHilo = *(int *)socket_server;
	// free(socket_server);

	int result_ok = 0;
	int result_error = -1;

	pthread_t hilo_cliente;
	while (1)
	{
		int socket_cliente = esperar_cliente(socketServerDeHilo);

		t_paquete *paquete_handshake = recibir_paquete_completo(socket_cliente);

		if (paquete_handshake == NULL)
		{
			log_error(logger, "Error al recibir el handshake.");
			send(socket_cliente, &result_error, sizeof(int), 0);
		}

		switch (paquete_handshake->codigo_operacion)
		{
		case HANDSHAKE_WORKER:
			t_handshakeWorker *paquete_handshake_worker = recibir_paquete_handshake_worker(paquete_handshake);
			log_info(logger, "El tipo de cliente recibido es: %s", paquete_handshake_worker->modulo);

			t_worker_conectada *worker = malloc(sizeof(t_worker_conectada));
			worker->id_worker = atoi(paquete_handshake_worker->id_worker);
			worker->libre = true;
			worker->cerrada = false;
			worker->socket_cliente = socket_cliente;

			sem_wait(&mutex_workers);
			list_add(workers_conectados, worker);
			contador_workers_libres++;
			contador_workers++;
			sem_post(&mutex_workers);

			// Despierta al planificador (nuevo recurso disponible)
			sem_post(&sem_hay_workers);

			mostrar_lista(workers_conectados);

			log_info(logger, "## Se conecta el Worker %d - Cantidad total de Workers: %d", worker->id_worker, contador_workers);

			pthread_create(&hilo_cliente, NULL, atender_worker, worker);
			pthread_detach(hilo_cliente);
			log_info(logger, "Se crea el hilo para atender workers");
			break;
		case HANDSHAKE_QUERY:
			t_handshakeQuery *paquete_handshake_query = recibir_paquete_handshake_query(paquete_handshake);
			log_info(logger, "El tipo de cliente recibido es: %s", paquete_handshake_query->modulo);
			log_info(logger, "El nombre del archivo recibido es: %s", paquete_handshake_query->nombre_query);
			log_info(logger, "La prioridad recibida de la query %s es %d", paquete_handshake_query->modulo, paquete_handshake_query->prioridad);

			t_propQuery *query = crear_query_para_ready(paquete_handshake_query->nombre_query);
			sem_wait(&mutex_querys);
			list_add(cola_querys_ready, query);
			sem_post(&mutex_querys);

			sem_post(&sem_hay_querys);

			int *socket_para_hilo = malloc(sizeof(int));
			*socket_para_hilo = socket_cliente;

			pthread_create(&hilo_cliente, NULL, atender_querys, socket_para_hilo);
			pthread_detach(hilo_cliente);
			log_info(logger, "Se crea el hilo para atender querys");

			break;
		default:
			log_error(logger, "Código de operación desconocido para recibir el identificador de IO");
			send(socket_cliente, &result_error, sizeof(int), 0);
			break;
		}
	}
}

void mostrar_lista(t_list *workers_conectados)
{
	for (int i = 0; i < list_size(workers_conectados); i++)
	{
		t_worker_conectada *worker = list_get(workers_conectados, i);
		log_info(logger, "Worker[%d] -> ID: %d | Libre: %d | Cerrada: %d | Socket: %d",
				 i, worker->id_worker, worker->libre, worker->cerrada, worker->socket_cliente);
	}
}

void *atender_querys(void *socket_server)
{

	int socket_server_deHilo = *(int *)socket_server;
	free(socket_server);

	log_info(logger, "Hilo query no tiene nada por ahora...");

	return NULL;
}

void *atender_worker(void *args)
{
	t_worker_conectada *worker = (t_worker_conectada *)args;

	int fd_cliente = worker->socket_cliente;

	log_info(logger, "Hilo WORKERS que todavia no hace nada...");
	/*
	while (1)
	{
		t_paquete *paquete = recibir_paquete(fd_cliente);

		switch (paquete->codigo_operacion)
		{
		case INSTR_READ:
			log_info(logger, "Se recibio algo de lecturas del worker...");
			//como almaceno las lecturas...???

			break;
		default:
			log_warning(logger, "Código de operación desconocido para dispatch: %d", paquete->codigo_operacion);
			break;
		}
		eliminar_paquete(paquete);
	}
	*/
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
	querys_exec = list_create();

	sem_init(&mutex_workers, 0, 1);
	sem_init(&mutex_querys, 0, 1);
	sem_init(&sem_hay_querys, 0, 0); // arranca en 0 (sin queries)
	sem_init(&sem_hay_workers, 0, 0);
}