#include "bitmap.h"

t_bitmap* bitmap_crear(const char* punto_montaje, int total_blocks) {
    // Declarar extern para usar el logger global
    extern t_log* logger;
    
    if (!punto_montaje) {
        if (logger) log_error(logger, "bitmap_crear: punto_montaje es NULL");
        else fprintf(stderr, "ERROR bitmap_crear: punto_montaje es NULL\n");
        return NULL;
    }
    
    if (total_blocks <= 0) {
        if (logger) log_error(logger, "bitmap_crear: total_blocks inválido: %d", total_blocks);
        else fprintf(stderr, "ERROR bitmap_crear: total_blocks inválido: %d\n", total_blocks);
        return NULL;
    }

    t_bitmap* bm = malloc(sizeof(t_bitmap));
    if (!bm) {
        if (logger) log_error(logger, "bitmap_crear: no se pudo asignar memoria para t_bitmap");
        else fprintf(stderr, "ERROR bitmap_crear: no se pudo asignar memoria para t_bitmap\n");
        return NULL;
    }

    bm->total_bits = total_blocks;
    bm->size_bytes = (size_t) ceil((double)total_blocks / 8);
    bm->filepath = string_from_format("%s/bitmap.bin", punto_montaje);

    if (!bm->filepath) {
        if (logger) log_error(logger, "bitmap_crear: no se pudo crear el filepath para el bitmap");
        else fprintf(stderr, "ERROR bitmap_crear: no se pudo crear el filepath para el bitmap\n");
        free(bm);
        return NULL;
    }

    if (logger) log_info(logger, "Creando bitmap en %s, total_blocks: %d, size_bytes: %zu", 
                        bm->filepath, total_blocks, bm->size_bytes);

    int fd = open(bm->filepath, O_RDWR | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR);
    if (fd == -1) {
        if (logger) log_error(logger, "bitmap_crear: no se pudo abrir/crear archivo %s - %s", 
                             bm->filepath, strerror(errno));
        else fprintf(stderr, "ERROR bitmap_crear: no se pudo abrir/crear archivo %s - %s\n", 
                    bm->filepath, strerror(errno));
        free(bm->filepath);
        free(bm);
        return NULL;
    }

    if (ftruncate(fd, bm->size_bytes) == -1) {
        if (logger) log_error(logger, "bitmap_crear: no se pudo truncar archivo a %zu bytes - %s", 
                             bm->size_bytes, strerror(errno));
        else fprintf(stderr, "ERROR bitmap_crear: no se pudo truncar archivo a %zu bytes - %s\n", 
                    bm->size_bytes, strerror(errno));
        close(fd);
        free(bm->filepath);
        free(bm);
        return NULL;
    }

    bm->data = mmap(NULL, bm->size_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);

    if (bm->data == MAP_FAILED) {
        if (logger) log_error(logger, "bitmap_crear: mmap falló para %s - %s", 
                             bm->filepath, strerror(errno));
        else fprintf(stderr, "ERROR bitmap_crear: mmap falló para %s - %s\n", 
                    bm->filepath, strerror(errno));
        free(bm->filepath);
        free(bm);
        return NULL;
    }

    // Inicialización en 0 del bitmap
    memset(bm->data, 0, bm->size_bytes);

    bm->bitarray = bitarray_create_with_mode(bm->data, bm->total_bits, LSB_FIRST);
    if (!bm->bitarray) {
        if (logger) log_error(logger, "bitmap_crear: bitarray_create_with_mode falló");
        else fprintf(stderr, "ERROR bitmap_crear: bitarray_create_with_mode falló\n");
        munmap(bm->data, bm->size_bytes);
        free(bm->filepath);
        free(bm);
        return NULL;
    }

    if (logger) log_info(logger, "Bitmap creado exitosamente - bits totales: %d", bm->total_bits);
    return bm;
}

void bitmap_ocupar(t_bitmap* bm, int bit_index) {
    if (!bm || !bm->bitarray || bit_index < 0 || bit_index >= bm->total_bits) return;
    pthread_mutex_lock(&mutex_bitmap);
    bitarray_set_bit(bm->bitarray, bit_index);
    pthread_mutex_unlock(&mutex_bitmap);
}

void bitmap_liberar(t_bitmap* bm, int bit_index) {
    if (!bm || !bm->bitarray || bit_index < 0 || bit_index >= bm->total_bits) return;
    pthread_mutex_lock(&mutex_bitmap);
    bitarray_clean_bit(bm->bitarray, bit_index);
    pthread_mutex_unlock(&mutex_bitmap);
}

bool bitmap_esta_ocupado(t_bitmap* bm, int bit_index) {
    if (!bm || !bm->bitarray || bit_index < 0 || bit_index >= bm->total_bits) return false;
    pthread_mutex_lock(&mutex_bitmap);
    bool resultado = bitarray_test_bit(bm->bitarray, bit_index);
    pthread_mutex_unlock(&mutex_bitmap);
    return resultado;
}

void bitmap_destruir(t_bitmap* bm) {
    if (bm) {
        if (bm->bitarray) {
            bitarray_destroy(bm->bitarray);
        }
        if (bm->data != MAP_FAILED) {
            munmap(bm->data, bm->size_bytes);
        }
        free(bm->filepath);
        free(bm);
    }
}
int bitmap_buscar_libre(t_bitmap* bm) {
    if (!bm || !bm->bitarray) return -1;
    pthread_mutex_lock(&mutex_bitmap);
    int libre = -1;
    for(int i = 0; i < bm->total_bits; i++) {
        if(!bitarray_test_bit(bm->bitarray, i)) {
            libre = i;
            break;
        }
    }
    pthread_mutex_unlock(&mutex_bitmap);
    return libre; // No hay bloques libres
}

int bitmap_reservar_bloque(t_bitmap* bm) {
    if (!bm || !bm->bitarray) return -1;

    pthread_mutex_lock(&mutex_bitmap);

    int libre = -1;
    for (int i = 0; i < bm->total_bits; i++) {
        if (!bitarray_test_bit(bm->bitarray, i)) {
            bitarray_set_bit(bm->bitarray, i);
            libre = i;
            break;
        }
    }

    pthread_mutex_unlock(&mutex_bitmap);
    return libre;
}
