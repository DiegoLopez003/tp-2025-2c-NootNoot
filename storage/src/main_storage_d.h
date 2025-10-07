#ifndef MAINSTORAGED_H_
#define MAINSTORAGED_H_

#include<commons/log.h>
#include<commons/config.h>
#include<conexiones_servidor.h>
#include <sys/stat.h>
#include <sys/types.h>
#include<dirent.h>

typedef struct
{
    int id_worker;
}t_worker;

//void iterator(char* value)
void borrar_contenido_directorio(char* path);
int evaluar_valor(char* valor_string);
void consulta_fresh();
void crear_contenido_directorio_nuevo();

#endif