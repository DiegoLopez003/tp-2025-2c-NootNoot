#ifndef WORKER_QUERY_H
#define WORKER_QUERY_H

#include <commons/collections/list.h>
#include "worker.h"
#include "worker_instrucciones.h"
#include "worker_memoria.h"

int worker_query_execute_all(t_worker* worker, t_list* instrucciones);

int worker_query_execute_instruction(t_worker* worker, t_instruccion* instr);

#endif