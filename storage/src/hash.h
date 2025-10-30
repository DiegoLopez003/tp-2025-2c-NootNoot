#ifndef HASH_H_
#define HASH_H_

#include <stdlib.h>
#include <string.h>
#include <commons/crypto.h>

char* funcion_hash(void*, size_t);
void fin_uso_hash(char* hash_generado);
#endif