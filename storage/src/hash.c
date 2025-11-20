#include <hash.h>


char* funcion_hash(void* direccionMemoria, size_t tamanioMemoria) {
    return crypto_md5(direccionMemoria, tamanioMemoria);
}

void fin_uso_hash(char* hash_generado){
    free(hash_generado);
};


void *mapear_bloque(int fd, size_t tamanio) {
    return mmap(0, tamanio, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
}

int sincronizar_bloque(void *mappeo, size_t tamanio) {
    return msync(mappeo, tamanio, MS_SYNC);
}