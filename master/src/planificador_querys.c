#include <planificador_querys.h>
//t_list *cola_querys_ready;

static int siguiente_id = 0;

t_propQuery *crear_query_para_ready(char *path) //se podria dejar en otro archivo o en main_master
{
    t_propQuery *query = malloc(sizeof(t_propQuery));
    query->path_query = path;
    query->id_query = siguiente_id++;
    query->estado_actual = READY;
    query->prioridad = 0;

    free(query);

    return query;
}

void planificador_corto_plazo()
{
    char *algoritmo = config_get_string_value(config, "ALGORITMO_PLANIFICACION");
    while (1)
    {
        switch (algoritmo_a_int(config_get_string_value(config, "ALGORITMO_PLANIFICACION")))
        {
        case 1:
            t_propQuery *query_ejecutar = list_get(cola_querys_ready, 0);
            list_remove(cola_querys_ready, 0);
            break;
        case 2:
            log_info(logger, "Aca va el algoritmo por prioridades con aging");

            ordernar_segun_prioridad(cola_querys_ready);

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

void asignar_a_un_worker_y_ejecutar(t_list *workers, char *algoritmo)
{

    if(list_is_empty(workers)){
        log_info(logger, "La lista de workers conectados se encuentra vacia");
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