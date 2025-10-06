#include "worker.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char* argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Uso: %s <config_path> <ID_Worker>\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char* config_path = argv[1];
    const char* worker_id = argv[2];

    t_worker* worker = worker_create(config_path, worker_id);
    if (!worker) {
        fprintf(stderr, "Error inicializando Worker\n");
        return EXIT_FAILURE;
    }

    log_info(worker->logger, "Worker %s esperando queries del Master...", worker->id);

    pause();


t_config* iniciar_config(void)
{
    t_config* nuevo_config = config_create("/home/utnso/tp-2025-2c-NootNoot/worker/ejemplo_worker.config");

    return nuevo_config;
}

t_log* iniciar_logger(void)
{
    t_log* nuevo_logger = log_create("/home/utnso/tp-2025-2c-NootNoot/worker/logger_worker.log", "WorkerControl", 1, LOG_LEVEL_INFO);

    return nuevo_logger;
}


void terminar_programa(int conexion, t_log* logger, t_config* config)
{
	/* Y por ultimo, hay que liberar lo que utilizamos (conexion, log y config) 
	  con las funciones de las commons y del TP mencionadas en el enunciado */
	log_destroy(logger);
	config_destroy(config);
	liberar_conexion(conexion);

}