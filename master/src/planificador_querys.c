#include <planificador_querys.h>
//t_list *cola_querys_ready;


static int siguiente_id = 0;

t_propQuery *crear_query_para_ready(char *nombre) //se podria dejar en otro archivo o en main_master
{
    t_propQuery *query = malloc(sizeof(t_propQuery));
    query->nombre_query = nombre;
    query->length_nombre_query = strlen(query->nombre_query);
    query->program_counter = 0;
    query->id_query = siguiente_id++;
    query->estado_actual = READY;
    query->prioridad = 0;

    free(query);

    return query;
}

void planificador_corto_plazo()
{
    char *algoritmo = config_get_string_value(config, "ALGORITMO_PLANIFICACION");
    t_propQuery *query_ejecutar;
    while (1)
    {
        switch (algoritmo_a_int(config_get_string_value(config, "ALGORITMO_PLANIFICACION")))
        {
        case 1:
            query_ejecutar = list_get(cola_querys_ready, 0);
            list_remove(cola_querys_ready, 0);
            break;
        case 2:
            log_info(logger, "Aca va el algoritmo por prioridades con aging");
            ordernar_segun_prioridad(cola_querys_ready);
            query_ejecutar = list_get(cola_querys_ready, 0);
            break;
        default:
            log_error(logger, "Algoritmo de planificacion no valido.");
            break;
        }
        asignar_a_un_worker_y_ejecutar(workers_conectados, algoritmo, query_ejecutar);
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

bool comparar_prioridad(void* a, void* b) {
    t_propQuery* q1 = (t_propQuery*)a;
    t_propQuery* q2 = (t_propQuery*)b;

    // Menor número = mayor prioridad -> debe ir antes
    return q1->prioridad < q2->prioridad;
}

t_list *ordernar_segun_prioridad(t_list *cola_querys_ready)
{
    list_sort(cola_querys_ready, comparar_prioridad);
    return cola_querys_ready;
}

void asignar_a_un_worker_y_ejecutar(t_list *workers, char *algoritmo, t_propQuery *query)
{

    if(list_is_empty(workers)){
        log_info(logger, "La lista de workers conectados se encuentra vacia");
    }

    t_worker_conectada *worker_libre = list_find(workers, esta_libre);

    if(worker_libre != NULL)
    {
        worker_libre->libre = false;
        contador_workers_libres--;
    }

    cambiar_estado_query(query, EXEC);
    list_add(querys_exec, query);

    // Envio paquete para avisar que hay un query en ejecucion

    t_paquete *paquete = crear_paquete(OP_EXEC_QUERY);

    agregar_a_paquete(paquete, &query->length_nombre_query, sizeof(int));
    agregar_a_paquete(paquete, (void*)query->nombre_query, query->length_nombre_query);
    agregar_a_paquete(paquete, &query->program_counter, sizeof(int));

    enviar_paquete(paquete, worker_libre->socket_cliente);

    eliminar_paquete(paquete);

}

void cambiar_estado_query(t_propQuery *query, t_estado_query nuevo_estado)
{
    //aca obtengo su tiempo en exec
    query->estado_actual = nuevo_estado;
    //tengo que agregar el tiempo como parte del struct de la query
}

bool esta_libre(void* elem)
{
    t_worker_conectada *worker = (t_worker_conectada*)elem;
    bool esta_libre = worker->libre;

    return esta_libre;
}