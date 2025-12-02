#ifndef ESTRUCTUAS_STORAGE_H_
#define ESTRUCTUAS_STORAGE_H_

#include<pthread.h>
#include<semaphore.h>
#include "main_storage_d.h"

extern pthread_mutex_t mutex_bitmap;
extern pthread_mutex_t mutex_blocks_hash;

// Mutex para proteger las operaciones en files
extern pthread_mutex_t mutex_file_operations;



#endif