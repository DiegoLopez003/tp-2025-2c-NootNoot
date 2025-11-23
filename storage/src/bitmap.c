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
    memset(bm->data, 0, bm->size_bytes);
    return bm;
}

void bitmap_ocupar(t_bitmap* bm, int bit_index) {
    if (bit_index < 0 || bit_index >= bm->total_bits) return;
    t_bitarray* ba = bitarray_create_with_mode(bm->data, bm->total_bits, LSB_FIRST);
    bitarray_set_bit(ba, bit_index);
    bitarray_destroy(ba);
}

void bitmap_liberar(t_bitmap* bm, int bit_index) {
    if (bit_index < 0 || bit_index >= bm->total_bits) return;
    t_bitarray* ba = bitarray_create_with_mode(bm->data, bm->total_bits, LSB_FIRST);
    bitarray_clean_bit(ba, bit_index);
    bitarray_destroy(ba);
}

bool bitmap_esta_ocupado(t_bitmap* bm, int bit_index) {
    if (bit_index < 0 || bit_index >= bm->total_bits) return false;
    t_bitarray* ba = bitarray_create_with_mode(bm->data, bm->total_bits, LSB_FIRST);
    bool ocupado = bitarray_test_bit(ba, bit_index);
    bitarray_destroy(ba);
    return ocupado;
}

void bitmap_destruir(t_bitmap* bm) {
    if (bm && bm->data != MAP_FAILED) {
        munmap(bm->data, bm->size_bytes);
    }
    free(bm->filepath);
    free(bm);
}

int bitmap_buscar_libre(t_bitmap* bm) {
    for(int i = 0; i < bm->total_bits; i++) {
        if(!bitmap_esta_ocupado(bm, i)) {
            return i;
        }
    }
    return -1; // No hay bloques libres
}