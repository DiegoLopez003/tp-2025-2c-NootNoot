#ifndef HASH_H_
#define HASH_H_

#include <stdlib.h>
#include <string.h>
#include <commons/crypto.h>
#include <sys/mman.h>

char* funcion_hash(void*, size_t);
void fin_uso_hash(char* );
void *mapear_bloque(int, size_t);
int sincronizar_bloque(void *, size_t);
#endif