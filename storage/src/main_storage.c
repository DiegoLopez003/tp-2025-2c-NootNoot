#include<main_storage.h>


//VARIABLES GLOBALES PARA TRATAR ARCHIVOS
t_log* logger;
t_config* config;
t_config* superblock_cfg;

//-------Variables globales para el superblock y el bitmap
t_config* superblock_cfg;
int fs_size;
int block_size;

t_bitarray* bitmap;
int bitmap_fd;
void* bitmap_mem;
int cantidad_bloques;
//-------ESTRUCTURAS DE DATOS PARA ARCHIVOS
typedef struct {
    char* nombre;
    char* tipo;               // Ej: "txt", "bin", etc.
    time_t fecha_creacion;
    time_t fecha_modificacion;
    char* permisos;           // Ej: "rwxr-xr-x"
    char* propietario;        // Usuario dueño del archivo
    uint32_t tamanio;         // Tamaño en bytes
    char* ubicacion;          // Ruta o identificador de ubicación en Storage
} t_archivo_metadata;

typedef struct {
    t_archivo_metadata metadata;
    void* datos;              // Puntero a los datos del archivo (puede ser array de bloques, etc.)
} t_archivo;


t_list* archivos_storage;
t_dictionary* archivos_por_nombre;






//VARIABLES GLOBALES PARA TRATAR EL MODULO WORKERS

int cantidad_workers = 0;








//PROTOTIPOS DE FUNCIONES 

//FUNCIONES QUE NO VAN PARA EL TP, PERO SIRVEN

static void to_lowercase(char *s);
bool funcionEvaluar(const char *s);


// Prototipos de funciones de operaciones de archivos
t_archivo* crear_archivo(const char* nombre, const char* tipo, const char* propietario, const char* permisos, const char* ubicacion);
t_archivo* abrir_archivo(const char* nombre);
int leer_archivo(t_archivo* archivo, void* buffer, uint32_t tamanio, uint32_t posicion);
int escribir_archivo(t_archivo* archivo, const void* buffer, uint32_t tamanio, uint32_t posicion);
int renombrar_archivo(t_archivo* archivo, const char* nuevo_nombre);
int mover_archivo(t_archivo* archivo, const char* nueva_ubicacion);
int truncar_archivo(t_archivo* archivo, uint32_t nuevo_tamanio);
int borrar_archivo(const char* nombre);
int cerrar_archivo(t_archivo* archivo);
int reposicionar_archivo(t_archivo* archivo, uint32_t nueva_posicion);


void crear_superblock_config(const char* path, int fs_size, int block_size);

void borrar_contenido_directorio(const char* path);
// Prototipos de funciones de manejo de clientes
void* manejar_cliente(void* arg);


// Prototipos de funciones para superblock y bitmap

void inicializar_bitmap(const char* path, int cantidad_bloques);
void destruir_bitmap();

int main(int argc, char* argv[]) 
{
    logger = log_create("logger_storage.log", "Storage", 1, LOG_LEVEL_INFO);
	config = config_create("ejemplo_storage.config");
    if (config == NULL) {
    	log_error(logger, "No se pudo abrir el archivo de configuración");
    	return EXIT_FAILURE;
	}

    // Obtener ruta raíz del FS
    char* punto_montaje = config_get_string_value(config, "PUNTO_MONTAJE");
    bool fresh_start = funcionEvaluar(config_get_string_value(config, "FRESH_START"));    

    if(fresh_start) {
        log_info(logger, "FRESH_START=TRUE: eliminando todo excepto el archivo de configuración y creando solo superblock.config");
        borrar_contenido_directorio(punto_montaje);

        int fs_size, block_size;
        printf("Ingrese el tamaño total del FS en bytes (FS_SIZE)(EJ.4096): ");
        scanf("%d", &fs_size);
        printf("Ingrese el tamaño de bloque en bytes (BLOCK_SIZE)(EJ.128): ");
        scanf("%d", &block_size);

        char superblock_path[256];
        snprintf(superblock_path, sizeof(superblock_path), "%s/superblock.config", punto_montaje);
        crear_superblock_config(superblock_path, fs_size, block_size); 

        superblock_cfg = config_create(superblock_path);
123        fs_size = config_get_int_value(superblock_cfg, "FS_SIZE");
        block_size = config_get_int_value(superblock_cfg, "BLOCK_SIZE");
        cantidad_bloques = fs_size / block_size;
        config_destroy(superblock_cfg);
    }

    //snprintf(superblock_path, sizeof(superblock_path), "%s/superblock.config", punto_montaje);


    //superblock_cfg = config_create(superblock_path);
    //fs_size = config_get_int_value(superblock_cfg, "FS_SIZE");
    //block_size = config_get_int_value(superblock_cfg, "BLOCK_SIZE");
    //cantidad_bloques = fs_size / block_size;
    //config_destroy(superblock_cfg);


    // Inicializar bitmap.bin
    //char bitmap_path[256];
    //snprintf(bitmap_path, sizeof(bitmap_path), "%s/bitmap.bin", punto_montaje);
    //inicializar_bitmap(bitmap_path, cantidad_bloques);


    //archivos_storage = list_create();
    //archivos_por_nombre = dictionary_create();


	char* puerto = config_get_string_value(config, "PUERTO_ESCUCHA");
    int server_fd = iniciar_servidor(puerto);

	log_info(logger, "Servidor listo para recibir al cliente");

	while (1) {
        int cliente_fd = esperar_cliente(server_fd);
        if (cliente_fd != -1) {
            pthread_t hilo;
            int* arg = malloc(sizeof(int));
            *arg = cliente_fd;

            pthread_create(&hilo, NULL, manejar_cliente, arg);
            pthread_detach(hilo);

            log_info(logger, "Nuevo cliente conectado");
        }
    }

    destruir_bitmap(); // Al final del programa
	return EXIT_SUCCESS;
}
/*
void iterator(char* value) {
	log_info(logger,"%s", value);
}
*/

void* manejar_cliente(void* arg) {
    int cliente_fd = *(int*)arg;
    free(arg);

    char worker_id [64];
    int bytes_recibidos = recv(cliente_fd, worker_id, sizeof(worker_id)-1,0);
    if(bytes_recibidos > 0){
        worker_id[bytes_recibidos] = '\0';
        cantidad_workers++;
        log_info(logger, "se conecta el worker %s - Cantidad de workers: %d", worker_id, cantidad_workers);
    }

    while (1) {
        int cod_op = recibir_operacion(cliente_fd);
        switch (cod_op) {
        case MENSAJE:
            recibir_mensaje(cliente_fd);
            break;
        case -1:
            log_info(logger, "Se desconecta el worker %s - cantidad de workers: %d", worker_id, cantidad_workers); 
            close(cliente_fd);
            cantidad_workers--;
            return NULL;
        default:
            log_warning(logger, "Operación desconocida");
            break;
        }
    }
}


/*
COMO ESTABA ANTES DE MODIFICARLO:
int main(int argc, char* argv[]) 
{
    logger = log_create("/home/utnso/tp-2025-2c-NootNoot/storage/logger_storage.log", "Storage", 1, LOG_LEVEL_INFO);
	config = config_create("/home/utnso/tp-2025-2c-NootNoot/storage/ejemplo_storage.config");
    
	char* puerto = config_get_string_value(config, "PUERTO_ESCUCHA");
    int server_fd = iniciar_servidor(puerto);

	log_info(logger, "Servidor listo para recibir al cliente");

	//int cliente_fd = esperar_cliente(server_fd);

	while (1) {
		int cod_op = recibir_operacion(cliente_fd);
		switch (cod_op) {
		case MENSAJE:
			recibir_mensaje(cliente_fd);
			break;
		case -1:
			log_error(logger, "el cliente se desconecto. Terminando servidor");
			return EXIT_FAILURE;
		default:
			log_warning(logger,"Operacion desconocida. No quieras meter la pata");
			break;
		}
	}
	return EXIT_SUCCESS;
}

*/

//OPERACIONES PARA ARCHIVOS
// Crear un archivo y agregarlo a las colecciones
t_archivo* crear_archivo(const char* nombre, const char* tipo, const char* propietario, const char* permisos, const char* ubicacion) {
    t_archivo* archivo = malloc(sizeof(t_archivo));
    archivo->metadata.nombre = strdup(nombre);
    archivo->metadata.tipo = strdup(tipo);
    archivo->metadata.fecha_creacion = time(NULL);
    archivo->metadata.fecha_modificacion = time(NULL);
    archivo->metadata.permisos = strdup(permisos);
    archivo->metadata.propietario = strdup(propietario);
    archivo->metadata.tamanio = 0;
    archivo->metadata.ubicacion = strdup(ubicacion);
    archivo->datos = NULL; // Inicialmente vacío

    list_add(archivos_storage, archivo);
    dictionary_put(archivos_por_nombre, archivo->metadata.nombre, archivo);

    return archivo;
}

// Abrir un archivo (buscar por nombre)
t_archivo* abrir_archivo(const char* nombre) {
    return dictionary_get(archivos_por_nombre, nombre);
}

// Leer datos del archivo
int leer_archivo(t_archivo* archivo, void* buffer, uint32_t tamanio, uint32_t posicion) {
    if (archivo == NULL || archivo->datos == NULL || posicion + tamanio > archivo->metadata.tamanio)
        return -1;
    memcpy(buffer, archivo->datos + posicion, tamanio);
    return tamanio;
}

// Escribir datos en el archivo
int escribir_archivo(t_archivo* archivo, const void* buffer, uint32_t tamanio, uint32_t posicion) {
    if (archivo == NULL)
        return -1;
    if (archivo->datos == NULL) {
        archivo->datos = malloc(posicion + tamanio);
        archivo->metadata.tamanio = posicion + tamanio;
    } else if (posicion + tamanio > archivo->metadata.tamanio) {
        archivo->datos = realloc(archivo->datos, posicion + tamanio);
        archivo->metadata.tamanio = posicion + tamanio;
    }
    memcpy(archivo->datos + posicion, buffer, tamanio);
    archivo->metadata.fecha_modificacion = time(NULL);
    return tamanio;
}

// Renombrar archivo
int renombrar_archivo(t_archivo* archivo, const char* nuevo_nombre) {
    if (archivo == NULL)
        return -1;
    free(archivo->metadata.nombre);
    archivo->metadata.nombre = strdup(nuevo_nombre);
    // Actualizar en el diccionario
    dictionary_remove(archivos_por_nombre, archivo->metadata.nombre);
    dictionary_put(archivos_por_nombre, nuevo_nombre, archivo);
    return 0;
}

// Mover archivo
int mover_archivo(t_archivo* archivo, const char* nueva_ubicacion) {
    if (archivo == NULL)
        return -1;
    free(archivo->metadata.ubicacion);
    archivo->metadata.ubicacion = strdup(nueva_ubicacion);
    archivo->metadata.fecha_modificacion = time(NULL);
    return 0;
}

// Truncar archivo
int truncar_archivo(t_archivo* archivo, uint32_t nuevo_tamanio) {
    if (archivo == NULL)
        return -1;
    archivo->datos = realloc(archivo->datos, nuevo_tamanio);
    archivo->metadata.tamanio = nuevo_tamanio;
    archivo->metadata.fecha_modificacion = time(NULL);
    return 0;
}

// Borrar archivo
int borrar_archivo(const char* nombre) {
    t_archivo* archivo = dictionary_remove(archivos_por_nombre, nombre);
    if (archivo == NULL)
        return -1;
    list_remove_element(archivos_storage, archivo);
    free(archivo->metadata.nombre);
    free(archivo->metadata.tipo);
    free(archivo->metadata.permisos);
    free(archivo->metadata.propietario);
    free(archivo->metadata.ubicacion);
    free(archivo->datos);
    free(archivo);
    return 0;
}

// Cerrar archivo (opcional, si manejas archivos abiertos)
int cerrar_archivo(t_archivo* archivo) {
    // Si tienes una estructura de archivos abiertos, aquí lo marcas como cerrado
    return 0;
}

// Reposicionar (puedes manejarlo con una estructura de archivos abiertos y posición)
int reposicionar_archivo(t_archivo* archivo, uint32_t nueva_posicion) {
    // Si tienes una estructura de archivos abiertos, actualiza la posición
    return 0;
}


//GENERANDO ARCHIVOS QUE PIDEN:


// Inicializar bitmap.bin usando mmap y bitarray de commons
void inicializar_bitmap(const char* path, int cantidad_bloques) {
    int bitmap_size = cantidad_bloques / 8;
    if (cantidad_bloques % 8 != 0) bitmap_size++;

    bitmap_fd = open(path, O_RDWR | O_CREAT, 0664);
    ftruncate(bitmap_fd, bitmap_size);

    bitmap_mem = mmap(NULL, bitmap_size, PROT_READ | PROT_WRITE, MAP_SHARED, bitmap_fd, 0);
    bitmap = bitarray_create_with_mode(bitmap_mem, bitmap_size, LSB_FIRST);

    // Opcional: inicializar todos los bits en 0 (libres) si es FRESH_START
    for (int i = 0; i < cantidad_bloques; i++) {
        bitarray_clean_bit(bitmap, i);
    }
}

// Liberar recursos del bitmap
void destruir_bitmap() {
    int bitmap_size = cantidad_bloques / 8;
    if (cantidad_bloques % 8 != 0) bitmap_size++;
    msync(bitmap_mem, bitmap_size, MS_SYNC);
    munmap(bitmap_mem, bitmap_size);
    close(bitmap_fd);
    bitarray_destroy(bitmap);
}

void borrar_contenido_directorio(const char* path) {
    DIR* dir = opendir(path);
    struct dirent* entry;
    char filepath[512];

    if (!dir) return;
    while ((entry = readdir(dir)) != NULL) {
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..") || strstr(entry->d_name, "ejemplo_storage.config"))
            continue;
        snprintf(filepath, sizeof(filepath), "%s/%s", path, entry->d_name);
        struct stat st;
        stat(filepath, &st);
        if (S_ISDIR(st.st_mode)) {
            borrar_contenido_directorio(filepath);
            rmdir(filepath);
        } else {
            remove(filepath);
        }
    }
    closedir(dir);
}

void crear_superblock_config(const char* path, int fs_size, int block_size) {
    FILE* file = fopen(path, "w");
    if (!file) return;
    fprintf(file, "FS_SIZE=%d\nBLOCK_SIZE=%d\n", fs_size, block_size);
    fclose(file);
}


// FUNCIONES QUE NO VAN PARA EL TP, PERO SIRVEN
// PARA PODER EVALUAR EL VALOR DEL CONFIG DEVUELTO

static void to_lowercase(char *s) {
    for (; *s; s++) {
        *s = tolower((unsigned char)*s);
    }
}

bool funcionEvaluar(const char *s) {
    if (s == NULL) {
        return false;
    }

    // Hacemos una copia mutable para manipular
    char buf[32];
    strncpy(buf, s, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    to_lowercase(buf);

    // Comparaciones comunes
    if (strcmp(buf, "true") == 0) return true;
    if (strcmp(buf, "1") == 0)    return true;
    if (strcmp(buf, "y") == 0)    return true;
    if (strcmp(buf, "yes") == 0)  return true;

    // En todos los demás casos lo consideramos false
    return false;
}