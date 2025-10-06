#include <planificador_querys.h>


t_propQuery crear_query_para_ready(char *path)
{
    t_propQuery *query = malloc(sizeof(t_propQuery));
    query->path_query = path;
    query->id_query = 0;
    query->id_query++;
    query->estado_actual = READY;
    query->priorirdad = 0;

    free(query);

    return query;
}

void planificador_corto_plazo(char *path_query)
{
    char *algoritmo = config_get_string_value(config, "ALGORITMO_PLANIFICACION");
    int nivelConstProv = 0;
    while (1)
    {
        t_list *cola_querys_ready = list_create();

        t_propQuery *query_obtenida = crear_query_para_ready(path_query);
        log_info(logger, "## Se conecta un Query Control para ejecutar la Query %s con prioridad %d - Id asignado: %d. Nivel multiprocesamiento %d", query_obtenida->path_query, query_obtenida->priorirdad, query_obtenida->id_query, nivelConstProv);

        list_add(cola_querys_ready, query_obtenida);
        switch (algoritmo_a_int(config_get_string_value(config, "ALGORITMO_PLANIFICACION")))
        {
        case 1:
            t_propQuery *query_ejecutar = list_get(cola_querys_ready, 0);
            list_remove(cola_querys_ready, 0);
            break;
        case 2:
            log_info(logger, "Aca va el algoritmo por prioridades con aging");
            break;
        default:
            log_error(logger, "Algoritmo de planificacion no valido.");
            break;
        }
        asignar_a_un_worker_y_ejecutar(workers_conectados, algoritmo);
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

void asignar_a_un_worker_y_ejecutar(t_list *workers, char *algoritmo)
{

    if(list_is_empty(workers)){
        log_infor(logger, "La lista de workers conectados se encuentra vacia");
    }

    t_worker_conectada *worker_libre = list_find(workers, esta_libre);

    if(worker_libre != NULL)
    {
        worker_libre->libre = false;
    }
}

bool esta_libre(void* elem)
{
    t_worker_conectada *worker = (t_worker_conectada*)elem;
    bool esta_libre = worker->libre;

    return esta_libre;
}