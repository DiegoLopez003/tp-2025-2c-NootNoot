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

void *atender_querys(void *query)
{
	t_propQuery *query_de_hilo = (t_propQuery *)query;

	log_info(logger, "Se crea el hilo para la query de nombre: %s", query_de_hilo->nombre_query);
	char buffer[64];
	int respuesta_desconexion = recv(query_de_hilo->fd_socket, buffer, sizeof(buffer), MSG_WAITALL);

	if (respuesta_desconexion == 0)
	{

		t_propQuery *query_buscada = buscar_query_por_id(cola_querys_ready, query_de_hilo->id_query);

		if (query_buscada) // si la query_buscada fue encontrada en la cola de ready's
		{
			enviar_a_exit(query_buscada);

			log_info(logger, "## Se desconecta un Query Control. Se finaliza la Query %d con prioridad %d. Nivel multiprocesamiento %d", query_buscada->id_query, query_buscada->prioridad, contador_workers);
			close(query_buscada->fd_socket);
		}

		query_buscada = buscar_query_por_id(querys_exec, query_de_hilo->id_query);

		if (query_buscada)
		{
			liberar_worker(query_buscada->id_query);
			list_remove_element(querys_exec, query_buscada);
			// finalizar_query_master(query_ejecutando); se agregara despues
		}
	}

	/*
	log_info(logger, "Evaluando el tipo de algoritmo y posterior tiempo_aging");

	if (strcmp(config_get_string_value(config, "ALGORITMO_PLANIFICACION"), "PRIORIDADES") == 0)
	{
		int tiempo_aging = config_get_int_value(config, "TIEMPO_AGING");

		usleep(tiempo_aging * 1000);

		t_propQuery *query_encontrada = buscar_query_por_id(cola_querys_ready, query_de_hilo->id_query);

		if (query_encontrada != NULL)
		{
			log_info(logger, "La query %d sigue esperando en READY, aumentando prioridad...", query_de_hilo->id_query);
			query_encontrada->prioridad--;
		}
	}
*/
	free(query_de_hilo);
	return NULL;
}

void liberar_worker(int idQ)
{
	t_worker_conectada *worker_encontrada = encontrar_worker_con_query(workers_conectados, idQ);
	if (worker_encontrada)
	{
		log_info(logger, "Se encontro el worker a liberar con id: %d", worker_encontrada->id_worker);
		worker_encontrada->libre = true;
		worker_encontrada->query_en_ejecucion = NULL;
		contador_workers_libres++;

		pedido_desalojo(worker_encontrada->socket_cliente);
	}
}

void *atender_worker(void *args)
{
	t_worker_conectada *worker = (t_worker_conectada *)args;

	char buffer[64];
	int respuesta_desconexion = recv(worker->socket_cliente, buffer, sizeof(buffer), MSG_WAITALL);

	if (respuesta_desconexion == 0)
	{
		t_worker_conectada *worker_encontrada = encontrar_worker_por_id(workers_conectados, worker->id_worker);
		if (worker_encontrada->query_en_ejecucion)
		{
			contador_workers--;
			log_error(logger, "## Se desconecta el Worker %d - Se finaliza la Query %d - Cantidad total de Workers: %d", worker_encontrada->id_worker, worker_encontrada->query_en_ejecucion->id_query, contador_workers);
			//log_info(logger, "## Se desconecta un Query Control. Se finaliza la Query %d con prioridad %d. Nivel multiprocesamiento %d", worker_encontrada->query_en_ejecucion->id_query, worker_encontrada->query_en_ejecucion->prioridad, contador_workers);

			list_remove_element(workers_conectados, worker_encontrada);

			t_paquete *paquete = crear_paquete(FIN_QUERY);
			char *motivo_fin_query = estado_a_string(DESCONEXION);
			int len_motivo_fin_query = strlen(motivo_fin_query);

			agregar_a_paquete(paquete, &motivo_fin_query, len_motivo_fin_query);
		}
		else
		{
			log_info(logger, "Se desconecta un worker sin query en ejecucion!");
			list_remove_element(workers_conectados, worker_encontrada);
		}
	}
	// revisar si ponerlo la desconexion en el while(1)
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
