#include <planificador_querys.h>

/*

listaDispositivos:
    ->t_propQuery
*/

t_propQuery crear_query_para_ready(char *path)
{
    t_propQuery *query = malloc(sizeof(t_propQuery));
    query->path_query = path;
    query->id_query = 0;
    query->id_query++;
    query->estado_actual = READY;

    free(query);
    return query;
}

void planificador_corto_plazo(char *path_query)
{
    char *algoritmo = config_get_string_value(config, "ALGORITMO_PLANIFICACION");

    while (1)
    {
        t_list *cola_querys_ready = list_create();

        t_propQuery query_obtenida = crear_query_para_ready(path_query);

        list_add(cola_querys_ready, query_obtenida);

        if (strcmp(algoritmo, "FIFO") == 0)
        {
            t_propQuery *query = list_get(cola_querys_ready, 0);
            list_remove(cola_querys_ready, 0);
            asignar_a_un_worker();
        }
    }
}