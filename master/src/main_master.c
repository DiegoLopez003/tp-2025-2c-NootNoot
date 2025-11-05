#include "main_master.h"

t_log *logger;
t_config *config;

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
	int *socketParaHilo = malloc(sizeof(int));
	*socketParaHilo = socket_server;

	log_info(logger, "[MAIN_MASTER] Iniciando conexiones...");
	pthread_t conexiones;
	pthread_create(&conexiones, NULL, iniciar_conexiones, socketParaHilo);
	pthread_detach(conexiones);

	inicializar_estructuras_master();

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

	// int result_ok = 0;
	int result_error = -1;

	pthread_t hilo_cliente;
	while (1)
	{
		int socket_cliente = esperar_cliente(socketServerDeHilo);

		t_paquete *paquete_handshake = recibir_paquete_completo(socket_cliente);

		if (paquete_handshake == NULL)
		{
			log_error(logger, "Error al recibir el handshake.");
			// send(socket_cliente, &result_error, sizeof(int), 0);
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
			worker->query_en_ejecucion = NULL;
			// worker->motivo = NULL;

			// bloqueo para que otros hilos no afecten la lista global
			pthread_mutex_lock(&mutex_worker);
			list_add(workers_conectados, worker);
			contador_workers_libres++;
			contador_workers++;
			pthread_mutex_unlock(&mutex_worker);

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

			t_propQuery *query = crear_query_para_ready(paquete_handshake_query->nombre_query, paquete_handshake_query->prioridad, socket_cliente);
			log_info(logger, "Query -> Nombre: %s | id_Query: %d | Estado actual: %s | Prioridad: %d", query->nombre_query, query->id_query, estado_a_string(query->estado_actual), query->prioridad);

			pthread_mutex_lock(&mutex_query);
			list_add(cola_querys_ready, query);
			pthread_mutex_unlock(&mutex_query);

			sem_post(&sem_hay_querys);

			t_propQuery *query_para_hilo = malloc(sizeof(t_propQuery));
			*query_para_hilo = *query;

			pthread_create(&hilo_cliente, NULL, atender_querys, query_para_hilo);
			pthread_detach(hilo_cliente);

			break;
		default:
			log_error(logger, "Código de operación desconocido para recibir el identificador de IO");
			send(socket_cliente, &result_error, sizeof(int), 0);
			break;
		}
	}
	return NULL;
}

void mostrar_lista(t_list *workers_conectados)
{
	pthread_mutex_lock(&mutex_worker);
	for (int i = 0; i < list_size(workers_conectados); i++)
	{
		t_worker_conectada *worker = list_get(workers_conectados, i);
		log_info(logger, "Worker[%d] -> ID: %d | Libre: %d | Cerrada: %d | Socket: %d",
				 i, worker->id_worker, worker->libre, worker->cerrada, worker->socket_cliente);
	}
	pthread_mutex_unlock(&mutex_worker);
}
// hilo de cada query
void *atender_querys(void *query)
{

	// Si quieren probar esto saquen los if's y solo dejen el logger y el close.

	/*

	Si la Query esta en READY -> la paso a EXIT y termino la Query.

	Si la Query esta en EXEC -> Notifico al Worker su desalojo, recibo del worker su contexto y lo paso a EXIT.

	*/
	t_propQuery *query_de_hilo = (t_propQuery *)query;

	log_info(logger, "Se crea el hilo para la query de nombre: %s", query_de_hilo->nombre_query);

	char buffer[64];
	int respuesta_desconexion = recv(query_de_hilo->fd_socket, buffer, sizeof(buffer), MSG_WAITALL);

	if (respuesta_desconexion == 0)
	{
		if (query_de_hilo->estado_actual == READY)
		{
			enviar_a_exit(query_de_hilo);

			log_info(logger, "## Se desconecta un Query Control. Se finaliza la Query %d con prioridad %d. Nivel multiprocesamiento %d", query_de_hilo->id_query, query_de_hilo->prioridad, contador_workers);
			close(query_de_hilo->fd_socket);
		}
		else if (query_de_hilo->estado_actual == EXEC)
		{
			t_propQuery* query_ejecutando = buscar_query_por_id(querys_exec, query_de_hilo->id_query);
			if(query_ejecutando)
			{
				liberar_worker(query_ejecutando->id_query);
				list_remove_element(querys_exec, query_ejecutando);
				//finalizar_query_master(query_ejecutando); se agregara despues
			}
		}
	}

	free(query_de_hilo);
	return NULL;
}

void liberar_worker(int idQ)
{
	t_worker_conectada* worker_encontrada = encontrar_worker_con_query(workers_conectados, idQ);
	if(worker_encontrada)
	{
		log_info(logger, "Se encontro el worker a liberar con id: %s", worker_encontrada->id_worker);
		worker_encontrada->libre = true;
		worker_encontrada->query_en_ejecucion = NULL;
		contador_workers_libres++;

		pedido_desalojo(worker_encontrada->id_worker, worker_encontrada->socket_cliente);
	}
}

t_propQuery *buscar_query_por_id(t_list *lista, int idQ)
{
	for (int i = 0; i < list_size(lista); i++)
	{
		t_propQuery *query = list_get(lista, i);
		if (query->id_query == idQ)
		{
			return query;
		}
	}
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
	return NULL;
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