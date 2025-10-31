#include <planificador_querys.h>

static int siguiente_id = 0;

t_propQuery *crear_query_para_ready(char *nombre, uint8_t prioridad, int fd_conexion) // se podria dejar en otro archivo o en main_master
{
    t_propQuery *query = malloc(sizeof(t_propQuery));
    query->nombre_query = nombre;
    query->length_nombre_query = strlen(query->nombre_query);
    query->program_counter = 0;
    query->id_query = siguiente_id++;
    query->estado_actual = READY;
    query->prioridad = prioridad;
    query->fd_socket = fd_conexion;

    return query;
}

void iniciar_planificador_corto_plazo()
{
    pthread_t hilo_planificador;

    pthread_create(&hilo_planificador, NULL, ciclo_planificador_corto_plazo, NULL);
    pthread_detach(hilo_planificador);
}

void *ciclo_planificador_corto_plazo()
{

    log_info(logger, "Inicia el planificador corto plazo!");
    while (1)
    {

        // Espera hasta que haya queries y workers disponibles
        sem_wait(&sem_hay_querys);
        sem_wait(&sem_hay_workers);

        // Verificamos listas
        pthread_mutex_lock(&mutex_query);
        bool hay_querys = !list_is_empty(cola_querys_ready);
        pthread_mutex_unlock(&mutex_query);

        pthread_mutex_lock(&mutex_worker);
        bool hay_workers = !list_is_empty(workers_conectados);
        pthread_mutex_unlock(&mutex_worker);

        if (!hay_querys || !hay_workers)
            continue;

        switch (algoritmo_a_int(config_get_string_value(config, "ALGORITMO_PLANIFICACION")))
        {
        case 1:
            algoritmo_fifo();
            break;
        case 2:
            log_info(logger, "Aca va el algoritmo por prioridades con aging");

            ordernar_segun_prioridad(cola_querys_ready);

            break;
        default:
            log_error(logger, "Algoritmo de planificacion no valido.");
            break;
        }
    }
}

int algoritmo_a_int(char *desdeLaConfig)
{
    if (strcmp(desdeLaConfig, "FIFO") == 0)
        return 1;
    if (strcmp(desdeLaConfig, "PRIORIDADES") == 0)
        return 2;
    else
        return -1;
}

void algoritmo_fifo()
{

    bool disponible = false;
    t_worker_conectada *worker = NULL;

    if (!list_is_empty(cola_querys_ready))
    {
        pthread_mutex_lock(&mutex_worker);
        for (int i = 0; i < list_size(workers_conectados); i++)
        {
            worker = list_get(workers_conectados, i);
            if (worker->libre)
            {
                worker->libre = false;
                disponible = true;
                contador_workers_libres--;
                break;
            }
            disponible = false;
        }
        pthread_mutex_unlock(&mutex_worker);

        if (disponible)
        {
            pthread_mutex_lock(&mutex_query);
            t_propQuery *query_ejecutar = list_get(cola_querys_ready, 0);
            list_remove(cola_querys_ready, 0);
            pthread_mutex_unlock(&mutex_query);

            cambiar_estado_query(query_ejecutar, EXEC);
            list_add(querys_exec, query_ejecutar);

            ejecutar_en_worker(query_ejecutar, worker);
            worker->query_en_ejecucion = query_ejecutar;
            log_info(logger, "## Se envía la Query %d (%d) al Worker %d", query_ejecutar->id_query, query_ejecutar->prioridad, worker->id_worker);
        }
    }
}

void algoritmo_prioridades()
{
    char *aging = config_get_string_value(config, "TIEMPO_AGING");
    int tiempo_aging = atoi(aging);

    bool disponible = false;
    t_worker_conectada *worker = NULL;

    ordernar_segun_prioridad();

    if (!list_is_empty(cola_querys_ready) && tiempo_aging == 0)
    {
        pthread_mutex_lock(&mutex_worker);
        for (int i = 0; i < list_size(workers_conectados); i++)
        {
            worker = list_get(workers_conectados, i);
            if (worker->libre)
            {
                worker->libre = false;
                disponible = true;
                contador_workers_libres--;
                break;
            }
            disponible = false;
        }
        pthread_mutex_unlock(&mutex_worker);
        if (disponible)
        {
            pthread_mutex_lock(&mutex_query);
            t_propQuery *query_ejecutar = list_get(cola_querys_ready, 0);
            list_remove(cola_querys_ready, 0);
            pthread_mutex_unlock(&mutex_query);

            cambiar_estado_query(query_ejecutar, EXEC);
            list_add(querys_exec, query_ejecutar);

            ejecutar_en_worker(query_ejecutar, worker);
            log_info(logger, "## Se envía la Query %d (%d) al Worker %d", query_ejecutar->id_query, query_ejecutar->prioridad, worker->id_worker);
        }
        else{
            t_propQuery *query_ejecutar = list_get(cola_querys_ready, 0); // Obtengo la query de la cola_ready
            list_sort(workers_conectados, comparar_prioridad_workers); // Busco el worker con la query con menor prioridad
            worker = list_get(workers_conectados, 0); // Obtengo el primer elemento de la lista workers_conectadas (ya esta ordenada segun la prioridad de la query)
        
            
            pedido_desalojo(worker->id_worker, worker->socket_cliente);
            
            log_info(logger, "Esperando respuesta del MODULO WORKER para el worker_id: %d", worker->id_worker);

            //me falta recibir o esperar la respuesta de parte del worker...

        }
    }
}

void pedido_desalojo(int id, int fd_cliente)
{
    t_paquete *paquete = crear_paquete(INTERRUPCION_DESALOJO);

    agregar_a_paquete(paquete, &id, sizeof(int));
    enviar_paquete(paquete, fd_cliente);
    destruir_paquete(paquete);
}


bool comparar_prioridad_workers(void *a, void* b)
{
    t_worker_conectada* worker_a = (t_worker_conectada*)a;
    t_worker_conectada* worker_b = (t_worker_conectada*)b;

    return worker_a->query_en_ejecucion->prioridad > worker_b->query_en_ejecucion->prioridad;
}

void pedido_desalojo()
{
    log_info(logger, "pedido de desalojo");
}

bool comparar_prioridad(void *a, void *b)
{
    t_propQuery *q1 = (t_propQuery *)a;
    t_propQuery *q2 = (t_propQuery *)b;

    // Menor número = mayor prioridad -> debe ir antes
    return q1->prioridad < q2->prioridad;
}

void *ordernar_segun_prioridad()
{
    list_sort(cola_querys_ready, comparar_prioridad);
}

void ejecutar_en_worker(t_propQuery *query, t_worker_conectada *worker_libre) // cambiar esta estructura
{

    // Envio paquete para avisar que hay un query en ejecucion

    t_paquete *paquete = crear_paquete(OP_EXEC_QUERY);

    agregar_a_paquete(paquete, &query->length_nombre_query, sizeof(int));
    agregar_a_paquete(paquete, (void *)query->nombre_query, query->length_nombre_query);
    agregar_a_paquete(paquete, &query->program_counter, sizeof(int));

    enviar_paquete(paquete, worker_libre->socket_cliente);

    eliminar_paquete(paquete);
}

t_propQuery* cambiar_estado_query(t_propQuery *query, t_estado_query nuevo_estado)
{
    // aca obtengo su tiempo en exec
    query->estado_actual = nuevo_estado;
    // tengo que agregar el tiempo como parte del struct de la query

    return query;
}

t_propQuery* enviar_a_exit(t_propQuery* query)
{
    cambiar_estado_query(query, EXIT);
    list_add(querys_exit, query);

    return query;
}

char *estado_a_string(t_estado_query estado)
{
    switch (estado)
    {
    case READY:
        return "READY";
    case EXEC:
        return "EXEC";
    case EXIT:
        return "EXIT";
    default:
        return "DESCONOCIDO";
    }
}