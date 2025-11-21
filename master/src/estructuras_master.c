#include "estructuras_master.h"

t_list *workers_conectados;
t_list *cola_querys_ready;
t_list *querys_exec;
t_list *querys_exit;

sem_t sem_inicio_planificacion;
sem_t sem_hay_querys;
sem_t sem_hay_workers;
sem_t avanzar;
sem_t sem_evento_planificador;

sem_t mutex_workers;
sem_t mutex_querys;

pthread_mutex_t mutex_ready = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_exec = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_exit = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_worker = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_query = PTHREAD_MUTEX_INITIALIZER;



void inicializar_estructuras_master()
{
    workers_conectados = list_create();
    cola_querys_ready = list_create();
    querys_exec = list_create();
    querys_exit = list_create();

    sem_init(&mutex_workers, 0, 1);
    sem_init(&mutex_querys, 0, 1);
    sem_init(&sem_hay_querys, 0, 0); // arranca en 0 (sin queries)
    sem_init(&sem_hay_workers, 0, 0);
    sem_init(&sem_evento_planificador, 0, 0);
}

void destruir_estructuras_master()
{
    list_destroy(workers_conectados);
    list_destroy(cola_querys_ready);
    list_destroy(querys_exec);
    list_destroy(querys_exit);
}