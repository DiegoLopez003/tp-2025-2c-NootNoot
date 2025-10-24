#include <main_query.h>

t_config *config;
t_log *logger;

int main(int argc, char *argv[])
{

    int socket_conexion;
    char *ip;
    char *puerto;

    char ruta_config[70];
    char *path_config = argv[1];
    sprintf(ruta_config, "/home/utnso/tp-2025-2c-NootNoot/query_control/%s.config", path_config);

    config = iniciar_config(ruta_config);
    logger = iniciar_logger();

    ip = config_get_string_value(config, "IP_MASTER");
    puerto = config_get_string_value(config, "PUERTO_MASTER");

    socket_conexion = crear_conexion_cliente(ip, puerto);

    log_info(logger, "## Conexión al Master exitosa. IP: %s, Puerto: %s", ip, puerto);

    t_paquete* paquete = crear_paquete_handshake_query("WORKER");
    enviar_paquete(paquete, socket_conexion);

    t_paths *path = malloc(sizeof(t_paths));
    if (path == NULL)
    {
        perror("Error al reservar memoria para path");
        exit(EXIT_FAILURE);
    }
    // uint8_t priori = 8;

    path->path_query = argv[2]; //"ruta2/ruta3/ruta4";
    path->length_path_query = strlen(path->path_query);
    path->prioridad = (uint8_t)atoi(argv[3]);

    t_buffer *buffer_resultado = llenar_buffer_master(path);

    crear_paquete_y_enviar_master(socket_conexion, MENSAJE_MASTER, buffer_resultado);

    log_info(logger, "## Solicitud de ejecución de Query: %s, prioridad: %s", path->path_query, argv[3]);

    //atender_mensajes_master(socket_conexion);

    free(path);
    terminar_programa(socket_conexion, logger, config);

    return 0;
}

void crear_paquete_handshake_query(char* modulo)
{
    t_paquete* paquete = crear_paquete(HANDSHAKE);

    int modulo_len = strlen(modulo) + 1;

    agregar_a_paquete(paquete, &modulo_len, sizeof(int));
    agregar_a_paquete(paquete, (void*)modulo, modulo_len);

    return paquete;
}
/*
//Falta crear la deserealizacion de cada codigo de operacion.
void atender_mensajes_master(int conexion)
{
    while (1)
    {
        t_paquete* paquete = recibir_paquete(conexion);

        switch(paquete->codigo_operacion)
        {
            case LECTURA_QUERY:
                log_info(logger, "# Lectura realizada: File <File:Tag>, contenido: <CONTENIDO>");
                break;
            case FIN_QUERY:
                log_info(logger, "## Query Finalizada - <MOTIVO>");
                break;
            default:
                log_warning(logger, "Codigo de operacion desconocido");
                break;
        }
    }
}
*/
t_config *iniciar_config(char *path_config)
{
    // t_config *nuevo_config = config_create("/home/utnso/tp-2025-2c-NootNoot/query_control/ejemplo_query.config");
    t_config *nuevo_config = config_create("ejemplo_query.config");
    return nuevo_config;
}

t_log *iniciar_logger(void)
{
    // t_log *nuevo_logger = log_create("/home/utnso/tp-2025-2c-NootNoot/query_control/logger_query.log", "QueryControl", 1, LOG_LEVEL_INFO);
    t_log *nuevo_logger = log_create("logger_query.log", "QueryControl", 1, LOG_LEVEL_INFO);
    return nuevo_logger;
}

void terminar_programa(int conexion, t_log *logger, t_config *config)
{
    /* Y por ultimo, hay que liberar lo que utilizamos (conexion, log y config)
      con las funciones de las commons y del TP mencionadas en el enunciado */
    log_destroy(logger);
    config_destroy(config);
    liberar_conexion(conexion);
}