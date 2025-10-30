#include <hash.h>

char* funcion_hash(void* espacioMemoria){
    return crypto_md5(espacioMemoria);
};