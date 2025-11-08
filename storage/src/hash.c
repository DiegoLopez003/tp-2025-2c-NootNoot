#include <hash.h>


char* funcion_hash(void* direccionMemoria, size_t tamanioMemoria) {

    char* copia_con_fin_de_cadena = malloc(tamanioMemoria + 1);
    memcpy(copia_con_fin_de_cadena, direccionMemoria, tamanioMemoria);

 
    copia_con_fin_de_cadena[tamanioMemoria] = '\0';
    char* hash_generado = crypto_md5(copia_con_fin_de_cadena, tamanioMemoria);


    free(copia_con_fin_de_cadena);

    // Devolvemos el hash — el llamador debe hacer free(hashMD5)
    return hash_generado;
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