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
			printf("Se recibio al cliente worker\n");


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
			log_info(logger, "## Se desconecta un Query Control. Se finaliza la Query %d con prioridad %d. Nivel multiprocesamiento %d", query_buscada->id_query, query_buscada->prioridad, contador_workers);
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

	pthread_mutex_lock(&mutex_worker);
	t_worker_conectada *worker_encontrada = encontrar_worker_con_query(workers_conectados, idQ);
	if (worker_encontrada)
	{
		log_info(logger, "Se encontro el worker a liberar con id: %d", worker_encontrada->id_worker);
		worker_encontrada->libre = true;
		worker_encontrada->query_en_ejecucion = NULL;
		contador_workers_libres++;
		// NOTA: pedido_desalojo debería enviar al socket del worker para que libere recursos,
		// pero la notificación al módulo query se debe hacer al socket de la query (si aplica).
		pedido_desalojo(worker_encontrada->socket_cliente);
	}
	pthread_mutex_unlock(&mutex_worker);
}

void *atender_worker(void *args)
{
	t_worker_conectada *worker = (t_worker_conectada *)args;

	while (1)
	{
		t_paquete *paquete = recibir_paquete_completo(worker->socket_cliente);

		if (!paquete)
		{
			// Buscamos el worker tomando mutex para evitar condiciones de carrera
			pthread_mutex_lock(&mutex_worker);
			t_worker_conectada *worker_encontrada = encontrar_worker_por_id(workers_conectados, worker->id_worker);

			if (!worker_encontrada)
			{
				// Puede que ya se haya eliminado por otro hilo; solo logueamos y salimos.
				log_warning(logger, "Worker %d ya no se encuentra en la lista (posible race). Finalizando hilo.", worker->id_worker);
				pthread_mutex_unlock(&mutex_worker);
				close(worker->socket_cliente);
				break;
			}

			// Si tenía una query en ejecución, notificamos a la query control con FIN_QUERY
			if (worker_encontrada->query_en_ejecucion)
			{
				// Protegemos contador y lista
				contador_workers--;
				log_error(logger, "## Se desconecta el Worker %d - Se finaliza la Query %d - Cantidad total de Workers: %d",
						  worker_encontrada->id_worker, worker_encontrada->query_en_ejecucion->id_query, contador_workers);

				// Removemos el worker de la lista
				list_remove_element(workers_conectados, worker_encontrada);

				// Construimos paquete FIN_QUERY y lo enviamos al socket de la query (no al del worker)
				t_paquete *paquete_fin = crear_paquete(FIN_QUERY);
				char *motivo_fin_query = motivo_to_string(DESCONEXION);
				uint32_t len_motivo_fin_query = strlen(motivo_fin_query);

				agregar_a_paquete(paquete_fin, &len_motivo_fin_query, sizeof(uint32_t));
				agregar_a_paquete(paquete_fin, (void *)motivo_fin_query, len_motivo_fin_query);

				// Obtenemos el socket del módulo query desde la estructura de la query
				int socket_query = worker_encontrada->query_en_ejecucion->fd_socket;

				enviar_paquete(paquete_fin, socket_query);
				eliminar_paquete(paquete_fin);

				// Liberar referencias en la estructura
				worker_encontrada->query_en_ejecucion = NULL;
				contador_workers_libres++; // *opcional,* si corresponde
			}
			else
			{
				log_info(logger, "Se desconecta un worker sin query en ejecucion! ID: %d", worker_encontrada->id_worker);
				list_remove_element(workers_conectados, worker_encontrada);
			}

			pthread_mutex_unlock(&mutex_worker);

			// Cerrar socket y terminar hilo (no seguir en el while)

			// Si allocaste memory para el worker en iniciar_conexiones, liberarlo aquí si corresponde:
			// free(worker_encontrada);   <-- sólo si esa memoria no se usa en otro lugar y si fue malloc'd.
			break;
		}

		switch (paquete->codigo_operacion)
		{
		case OP_RESPUESTA_DESALOJO:
			log_info(logger, "DEBAJO DE OP_RESPUESTA");
			int desplazamiento = 0;
			log_info(logger, "ARRIBA DEL DESEREALIZAR");
			int valor_pc = deserializar_int(paquete->buffer->stream, &desplazamiento); //recibir_paquete_pc(paquete);
			log_info(logger, "DEBAJO DEL DESEREALIZAR");

			worker->query_en_ejecucion->program_counter = valor_pc;
			log_info(logger, "Se recibio el contexto con pc: %d", worker->query_en_ejecucion->program_counter);
			break;
		default:
			log_warning(logger, "Código de operación desconocido para dispatch: %d", paquete->codigo_operacion);
			break;
		}
		eliminar_paquete(paquete);
	}
	log_info(logger, "Finalizando hilo atender_worker para worker ID %d. Cerrando socket %d", worker->id_worker, worker->socket_cliente);
	close(worker->socket_cliente);
	return NULL;
}

/*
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
		*/