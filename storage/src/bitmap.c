#include "bitmap.h"

t_bitmap* bitmap_crear(const char* punto_montaje, int total_blocks) {
    t_bitmap* bm = malloc(sizeof(t_bitmap));
    bm->total_bits = total_blocks;
    bm->size_bytes = (size_t) ceil((double)total_blocks / 8);
    bm->filepath = string_from_format("%s/bitmap.bin", punto_montaje);

    int fd = open(bm->filepath, O_RDWR | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR);
    if (fd == -1) {
        perror("bitmap_crear: open");
        free(bm->filepath);
        free(bm);
        return NULL;
    }

    ftruncate(fd, bm->size_bytes);
    bm->data = mmap(NULL, bm->size_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);

    if (bm->data == MAP_FAILED) {
        perror("bitmap_crear: mmap");
        free(bm->filepath);
        free(bm);
        return NULL;
    }

    //Inicializacion en 0 del bitmap
    bm->bitarray = bitarray_create_with_mode(bm->data, bm->total_bits, LSB_FIRST);
    if (!bm->bitarray) {
        munmap(bm->data, bm->size_bytes);
        free(bm->filepath);
        free(bm);
        return NULL;
    }
    memset(bm->data, 0, bm->size_bytes);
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