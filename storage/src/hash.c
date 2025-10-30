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