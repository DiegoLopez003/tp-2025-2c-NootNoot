#include "worker_instrucciones.h"
#include "worker.h"

static char* str_trim(char* s) {
    if (!s) return s;
    // trim left
    while(isspace((unsigned char)*s)) s++;
    if (*s == 0) return s;
    // trim right
    char* end = s + strlen(s) - 1;
    while(end > s && isspace((unsigned char)*end)) end--;
    end[1] = '\0';
    return s;
}

// divide token del formato FILE:TAG en file_out y tag_out (strdup) 
// devuelve 0 si ok, -1 si formato inválido 
static int split_file_tag(const char* token, char** file_out, char** tag_out) {
    if (!token) return -1;
    const char* colon = strchr(token, ':');
    if (!colon) return -1;
    size_t file_len = colon - token;
    size_t tag_len = strlen(token) - file_len - 1;
    if (file_len == 0 || tag_len == 0) return -1;
    *file_out = strndup(token, file_len);
    *tag_out  = strndup(colon + 1, tag_len);
    return 0;
}

const char* worker_instruccion_nombre_sin_param(const t_instruccion* instr) {
    if (!instr) return "INVALID";
    switch (instr->tipo) {
        case INSTR_CREATE:   return "CREATE";
        case INSTR_TRUNCATE: return "TRUNCATE";
        case INSTR_WRITE:    return "WRITE";
        case INSTR_READ:     return "READ";
        case INSTR_TAG:      return "TAG";
        case INSTR_COMMIT:   return "COMMIT";
        case INSTR_FLUSH:    return "FLUSH";
        case INSTR_DELETE:   return "DELETE";
        case INSTR_END:      return "END";
        default:             return "INVALID";
    }
}

t_instruccion* worker_instruccion_parsear_linea(const char* linea_orig, t_log* logger, int pc) {
    if (!linea_orig) return NULL;
    // copiar porque strtok modifica
    char* copia = strdup(linea_orig);
    char* linea = str_trim(copia);
    if (!linea || *linea == '\0') { free(copia); return NULL; }

    char* saveptr = NULL;
    char* token = strtok_r(linea, " \t\n", &saveptr);
    if (!token) { free(copia); return NULL; }

    t_instruccion* instr = calloc(1, sizeof(t_instruccion));
    instr->pc = pc;
    instr->base = -1;
    instr->size = -1;

    if (strcasecmp(token, "CREATE") == 0) {
        instr->tipo = INSTR_CREATE;
        char* filetag = strtok_r(NULL, " \t\n", &saveptr);
        if (!filetag || split_file_tag(filetag, &instr->file, &instr->tag) != 0) {
            log_error(logger, "Parse error CREATE en linea %d", pc);
            instr->tipo = INSTR_INVALID;
        }
    }
    else if (strcasecmp(token, "TRUNCATE") == 0) {
        instr->tipo = INSTR_TRUNCATE;
        char* filetag = strtok_r(NULL, " \t\n", &saveptr);
        char* size_s   = strtok_r(NULL, " \t\n", &saveptr);
        if (!filetag || !size_s || split_file_tag(filetag, &instr->file, &instr->tag) != 0) {
            log_error(logger, "Parse error TRUNCATE en linea %d", pc);
            instr->tipo = INSTR_INVALID;
        } else {
            instr->size = strtoll(size_s, NULL, 10);
        }
    }
    else if (strcasecmp(token, "WRITE") == 0) {
        instr->tipo = INSTR_WRITE;
        char* filetag = strtok_r(NULL, " \t\n", &saveptr);
        char* base_s  = strtok_r(NULL, " \t\n", &saveptr);
        char* contenido = strtok_r(NULL, "\n", &saveptr);
        if (!filetag || !base_s || !contenido || split_file_tag(filetag, &instr->file, &instr->tag) != 0) {
            log_error(logger, "Parse error WRITE en linea %d", pc);
            instr->tipo = INSTR_INVALID;
        } else {
            instr->base = strtoll(base_s, NULL, 10);
            char* cont_trim = str_trim(contenido);
            instr->contenido = strdup(cont_trim);
        }
    }
    else if (strcasecmp(token, "READ") == 0) {
        instr->tipo = INSTR_READ;
        char* filetag = strtok_r(NULL, " \t\n", &saveptr);
        char* base_s  = strtok_r(NULL, " \t\n", &saveptr);
        char* size_s  = strtok_r(NULL, " \t\n", &saveptr);
        if (!filetag || !base_s || !size_s || split_file_tag(filetag, &instr->file, &instr->tag) != 0) {
            log_error(logger, "Parse error READ en linea %d", pc);
            instr->tipo = INSTR_INVALID;
        } else {
            instr->base = strtoll(base_s, NULL, 10);
            instr->size = strtoll(size_s, NULL, 10);
        }
    }
    else if (strcasecmp(token, "TAG") == 0) {
        instr->tipo = INSTR_TAG;
        char* origen = strtok_r(NULL, " \t\n", &saveptr);
        char* destino= strtok_r(NULL, " \t\n", &saveptr);
        if (!origen || !destino) {
            log_error(logger, "Parse error TAG (falta params) linea %d", pc);
            instr->tipo = INSTR_INVALID;
        } else {
            if (split_file_tag(origen, &instr->file, &instr->tag) != 0 ||
                split_file_tag(destino, &instr->file_destino, &instr->tag_destino) != 0) {
                log_error(logger, "Parse error TAG (format) linea %d", pc);
                instr->tipo = INSTR_INVALID;
            }
        }
    }
    else if (strcasecmp(token, "COMMIT") == 0) {
        instr->tipo = INSTR_COMMIT;
        char* filetag = strtok_r(NULL, " \t\n", &saveptr);
        if (!filetag || split_file_tag(filetag, &instr->file, &instr->tag) != 0) {
            log_error(logger, "Parse error COMMIT linea %d", pc);
            instr->tipo = INSTR_INVALID;
        }
    }
    else if (strcasecmp(token, "FLUSH") == 0) {
        instr->tipo = INSTR_FLUSH;
        char* filetag = strtok_r(NULL, " \t\n", &saveptr);
        if (!filetag || split_file_tag(filetag, &instr->file, &instr->tag) != 0) {
            log_error(logger, "Parse error FLUSH linea %d", pc);
            instr->tipo = INSTR_INVALID;
        }
    }
    else if (strcasecmp(token, "DELETE") == 0) {
        instr->tipo = INSTR_DELETE;
        char* filetag = strtok_r(NULL, " \t\n", &saveptr);
        if (!filetag || split_file_tag(filetag, &instr->file, &instr->tag) != 0) {
            log_error(logger, "Parse error DELETE linea %d", pc);
            instr->tipo = INSTR_INVALID;
        }
    }
    else if (strcasecmp(token, "END") == 0) {
        instr->tipo = INSTR_END;
    }
    else {
        instr->tipo = INSTR_INVALID;
        log_error(logger, "Instrucción desconocida '%s' en linea %d", token, pc);
    }

    free(copia);
    return instr;
}

t_list* worker_instrucciones_cargar(const char* filepath, int start_pc, t_log* logger) {
    if (!filepath) return NULL;
    FILE* f = fopen(filepath, "r");
    if (!f) {
        log_error(logger, "No se pudo abrir script: %s", filepath);
        return NULL;
    }

    t_list* lista = list_create();
    char* line = NULL;
    size_t len = 0;
    ssize_t read;
    int linea_num = 0;

    while ((read = getline(&line, &len, f)) != -1) {
        if (linea_num < start_pc) {
            linea_num++;
            continue;
        }

        t_instruccion* instr = worker_instruccion_parsear_linea(line, logger, linea_num);
        if (instr) {
            log_info(logger, "Instrucción parseada: %s - PC: %d",
                     worker_instruccion_nombre_sin_param(instr), instr->pc);
            list_add(lista, instr);
        } else {
            // linea vacía -> ignorar
        }
        linea_num++;
    }

    free(line);
    fclose(f);
    return lista;
}

void worker_instruccion_destroy(t_instruccion* instr) {
    if (!instr) return;
    free(instr->file);
    free(instr->tag);
    free(instr->file_destino);
    free(instr->tag_destino);
    free(instr->contenido);
    free(instr);
}

void worker_instrucciones_destroy_list(t_list* instrucciones) {
    if (!instrucciones) return;
    for (int i = 0; i < list_size(instrucciones); i++) {
        t_instruccion* instr = list_get(instrucciones, i);
        worker_instruccion_destroy(instr);
    }
    list_destroy(instrucciones);
}

t_archivo_worker* archivo_worker_create(const char* file, const char* tag) {
    t_archivo_worker* a = malloc(sizeof(t_archivo_worker));
    a->file = strdup(file);
    a->tag = strdup(tag);
    a->size = 0;
    a->state = FILE_STATE_WORK_IN_PROGRESS;
    a->paginas = dictionary_create();
    return a;
}

void archivo_worker_destroy(void* archivo_ptr) {
    t_archivo_worker* a = (t_archivo_worker*)archivo_ptr;
    if (!a) return;

    void _destroy_entry(void* value) {
        free(value);
    }
    dictionary_destroy_and_destroy_elements(a->paginas, _destroy_entry);

    free(a->file);
    free(a->tag);
    free(a);
}

t_archivo_worker* worker_archivo_buscar(t_worker* w, const char* file, const char* tag) {
    pthread_mutex_lock(&w->archivos_mutex);
    t_archivo_worker* result = NULL;

    for (int i = 0; i < list_size(w->archivos); i++) {
        t_archivo_worker* a = list_get(w->archivos, i);
        if (strcmp(a->file, file) == 0 && strcmp(a->tag, tag) == 0) {
            result = a;
            break;
        }
    }

    pthread_mutex_unlock(&w->archivos_mutex);
    return result;
}

int worker_archivo_agregar(t_worker* w, t_archivo_worker* archivo) {
    pthread_mutex_lock(&w->archivos_mutex);

    for (int i = 0; i < list_size(w->archivos); i++) {
        t_archivo_worker* a = list_get(w->archivos, i);
        if (strcmp(a->file, archivo->file) == 0 && strcmp(a->tag, archivo->tag) == 0) {
            pthread_mutex_unlock(&w->archivos_mutex);
            return -1;
        }
    }

    list_add(w->archivos, archivo);

    pthread_mutex_unlock(&w->archivos_mutex);
    return 0;
}

int worker_archivo_eliminar(t_worker* w, const char* file, const char* tag) {
    pthread_mutex_lock(&w->archivos_mutex);
    int result = -1;

    for (int i = 0; i < list_size(w->archivos); i++) {
        t_archivo_worker* a = list_get(w->archivos, i);
        if (strcmp(a->file, file) == 0 && strcmp(a->tag, tag) == 0) {
            // liberar páginas en memoria interna
            void _free_page(char* key, void* value) {
                int frame = *(int*)value;
                if (frame >= 0 && frame < w->memoria->cant_frames) {
                    w->memoria->tabla_paginas[frame].ocupado = 0;
                    w->memoria->tabla_paginas[frame].bit_uso = 0;
                    w->memoria->tabla_paginas[frame].bit_modificado = 0;
                }
                free(value);
            }
            dictionary_iterator(a->paginas, _free_page);

            list_remove_and_destroy_element(w->archivos, i, archivo_worker_destroy);
            result = 0;
            break;
        }
    }

    pthread_mutex_unlock(&w->archivos_mutex);
    return result;
}

int worker_archivo_truncar(t_worker* w, const char* file, const char* tag, uint32_t new_size) {
    pthread_mutex_lock(&w->archivos_mutex);

    t_archivo_worker* a = worker_archivo_buscar(w, file, tag);
    if (!a) {
        pthread_mutex_unlock(&w->archivos_mutex);
        return -1;
    }

    if (a->state == FILE_STATE_COMMITED) {
        pthread_mutex_unlock(&w->archivos_mutex);
        return -1;
    }

    if (new_size % w->block_size != 0) {
        pthread_mutex_unlock(&w->archivos_mutex);
        return -1; 
    }

    uint32_t old_pages = a->size / w->block_size;
    uint32_t new_pages = new_size / w->block_size;

    // si reduce tamaño: liberar páginas sobrantes
    if (new_pages < old_pages) {
        for (uint32_t p = new_pages; p < old_pages; p++) {
            char* key = string_itoa(p);
            int* frame_ptr = dictionary_remove(a->paginas, key);
            if (frame_ptr) {
                int frame = *frame_ptr;
                if (frame >= 0 && frame < w->memoria->cant_frames) {
                    w->memoria->tabla_paginas[frame].ocupado = 0;
                    w->memoria->tabla_paginas[frame].bit_uso = 0;
                    w->memoria->tabla_paginas[frame].bit_modificado = 0;
                }
                free(frame_ptr);
            }
            free(key);
        }
    }

    a->size = new_size;

    pthread_mutex_unlock(&w->archivos_mutex);
    return 0;
}