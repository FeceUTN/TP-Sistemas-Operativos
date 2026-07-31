#include "headers/memoria.h"
#include "headers/coordinacion.h"
#include "headers/operaciones.h"

uint32_t memoria_total_disponible() {
    uint32_t total = 0;

    pthread_mutex_lock(&mutex_lista_sticks);
    for (int i = 0; i < list_size(lista_memory_sticks); i++) {
        t_memory_stick* stick = list_get(lista_memory_sticks, i);
        if (!stick->conectado) continue;   // un stick caido ya no aporta memoria
        total += stick->tamanio;
    }
    pthread_mutex_unlock(&mutex_lista_sticks);

    return total;
}

int espacioLibre(){
    t_list* huecos = obtener_huecos_libres();
    int libre = 0;
    for (int i = 0; i < list_size(huecos); i++) {
        t_hueco* h = list_get(huecos, i);
        libre += h->tamanio;
        free(h);
    }
    list_destroy(huecos);
    return libre;
}

void agregar_proceso(t_proceso* proc) {
    char pid_str[12];
    snprintf(pid_str, sizeof(pid_str), "%u", proc->PID);
    pthread_mutex_lock(&mutex_tabla_procesos);
    dictionary_put(tabla_procesos, pid_str, proc);
    pthread_mutex_unlock(&mutex_tabla_procesos);
}

t_proceso* obtener_proceso(uint32_t pid){
    char pid_str[12];
    snprintf(pid_str, sizeof(pid_str), "%u", pid);
    return (t_proceso*) dictionary_get(tabla_procesos, pid_str);
}

t_contexto* crear_contexto() {
    t_contexto* contexto = malloc(sizeof(t_contexto));
    contexto->PC = 0;
    contexto->EAX = 0;
    contexto->EBX = 0;
    contexto->ECX = 0;
    contexto->EDX = 0;
    contexto->SI = 0;
    contexto->DI = 0;
    contexto->AX = 0;
    contexto->BX = 0;
    contexto->CX = 0;
    contexto->DX = 0;
    contexto->tabla_segmentos = list_create();
    return contexto;
}

t_proceso* crear_proceso(uint32_t pid, char* path) {
    t_proceso* proc = malloc(sizeof(t_proceso));
    proc->PID = pid;
 
    char* base_path = config_get_string_value(config, "PATH_SCRIPTS");
    size_t len = strlen(base_path) + strlen(path) + 2;
    proc->ruta = malloc(len);
    snprintf(proc->ruta, len, "%s/%s", base_path, path);
 
    proc->instrucciones = NULL;
    proc->cant_instrucciones = 0;
    proc->contexto = crear_contexto();

    if (cargarInstrucciones(proc) < 0) {
        log_error(logger, "Error al cargar las instrucciones del archivo: %s", proc->ruta);
    }
 
    log_info(logger, "## PID: %u - Proceso Creado", pid);
    return proc;
}

int crear_segmento(uint32_t pid, uint32_t seg_id, uint32_t tamanio) {
    uint32_t seg_max = (uint32_t) config_get_long_value(config, "SEGMENT_MAX_SIZE");
    if (tamanio > seg_max) {
        log_error(logger, "Tamanio de segmento %u excede el maximo %u", tamanio, seg_max);
        return -1;
    }
 
    pthread_mutex_lock(&mutex_tabla_procesos);
    t_proceso* proc = obtener_proceso(pid);
    if (proc == NULL) {
        pthread_mutex_unlock(&mutex_tabla_procesos);
        return -1;
    }
 
    t_hueco* hueco = seleccionar_hueco(tamanio);
 
    if (hueco == NULL) {
        if (hay_espacio_total(tamanio)) {
            pthread_mutex_unlock(&mutex_tabla_procesos);
            if (solicitar_compactacion_KScheduler() != 0) {
                return -1;
            }
            pthread_mutex_lock(&mutex_compactacion);
            compactar_memoria();
            pthread_mutex_unlock(&mutex_compactacion);
            int res = notificar_fin_compactacion_KScheduler();
            pthread_mutex_lock(&mutex_tabla_procesos);
            hueco = seleccionar_hueco(tamanio);
            if (hueco == NULL || res < 0) {
                pthread_mutex_unlock(&mutex_tabla_procesos);
                return -1;
            }
        } else {
            pthread_mutex_unlock(&mutex_tabla_procesos);
            /* Los DOS casos son transitorios: la memoria puede liberarse,
             * compactarse, o CRECER al conectarse un Memory Stick nuevo en
             * runtime. En ninguno corresponde finalizar el proceso; se los
             * distingue solo para poder informar distinto:
             *  -3: no entra ni vaciando todo a SWAP -> hace falta un stick nuevo.
             *  -2: no hay lugar libre ahora, alcanza con que alguien libere. */
            uint32_t total = memoria_total_disponible();
            if (tamanio > total) {
                log_warning(logger,
                    "## PID: %u - Segmento de %u bytes excede la memoria total del sistema (%u bytes) - se requiere conectar un nuevo Memory Stick",
                    pid, tamanio, total);
                return -3;
            }
            return -2;
        }
    }
 
    t_segmento* seg = malloc(sizeof(t_segmento));
    seg->id = seg_id;
    seg->base = hueco->base;
    seg->limite = tamanio;
    free(hueco);
 
    list_add(proc->contexto->tabla_segmentos, seg);
    pthread_mutex_unlock(&mutex_tabla_procesos);
 
    log_info(logger, "## PID: %u - Segmento Creado %u - Tamaño: %u", pid, seg_id, tamanio);
    return 0;
}
 
int hay_espacio_total(uint32_t tamanio) {
    t_list* huecos = obtener_huecos_libres();
    uint32_t libre = 0;
    for (int i = 0; i < list_size(huecos); i++) {
        t_hueco* h = list_get(huecos, i);
        libre += h->tamanio;
        free(h);
    }
    list_destroy(huecos);
    return libre >= tamanio;
}


bool ordenar_por_base(void* a, void* b) {
    return ((t_segmento*)a)->base < ((t_segmento*)b)->base;
}

static t_list* obtener_procesos_reales() {
    t_list* resultado = list_create();

    void agregar_si_es_proceso(char* key, void* value) {
        size_t len = strlen(key);
        bool es_entrada_swap = (len > 5 && strcmp(key + len - 5, "_swap") == 0);
        if (!es_entrada_swap) {
            list_add(resultado, value);
        }
    }

    dictionary_iterator(tabla_procesos, agregar_si_es_proceso);
    return resultado;
}

t_list* obtener_huecos_libres() {
    t_list* huecos = list_create();
    uint32_t total = memoria_total_disponible();
    t_list* segmentos_activos = list_create();

    t_list* procesos = obtener_procesos_reales();
    for (int i = 0; i < list_size(procesos); i++) {
        t_proceso* proc = (t_proceso*) list_get(procesos, i);
        if (proc->contexto != NULL) {
            list_add_all(segmentos_activos, proc->contexto->tabla_segmentos);
        }
    }
    list_destroy(procesos);

    list_sort(segmentos_activos, ordenar_por_base);

    uint32_t cursor = 0;
    for (int i = 0; i < list_size(segmentos_activos); i++) {
        t_segmento* seg = list_get(segmentos_activos, i);
        if (seg->base > cursor) {
            t_hueco* h = malloc(sizeof(t_hueco));
            h->base = cursor;
            h->tamanio = seg->base - cursor;
            list_add(huecos, h);
        }
        cursor = seg->base + seg->limite;
    }

    if (total > cursor) {
        t_hueco* h = malloc(sizeof(t_hueco));
        h->base = cursor;
        h->tamanio = total - cursor;
        list_add(huecos, h);
    }

    list_destroy(segmentos_activos);
    return huecos;
}

t_hueco* seleccionar_hueco(uint32_t tamanio) {
    char* estrategia = config_get_string_value(config, "ALLOCATION_STRATEGY");
    if (strcmp(estrategia, "BEST") == 0) {
        return buscar_hueco_best_fit(tamanio);
    } else if (strcmp(estrategia, "WORST") == 0) {
        return buscar_hueco_worst_fit(tamanio);
    } else {
        log_error(logger, "Error: El algoritmo %s no existe", estrategia);
        return NULL;
    }
}

t_hueco* buscar_hueco_best_fit(uint32_t tamanio){
    t_list* huecos = obtener_huecos_libres();
    t_hueco* mejor = NULL;
    uint32_t menor_dif = UINT32_MAX;
 
    for (int i = 0; i < list_size(huecos); i++) {
        t_hueco* h = list_get(huecos, i);
        if (h->tamanio >= tamanio) {
            uint32_t dif = h->tamanio - tamanio;
            if (dif < menor_dif) {
                menor_dif = dif;
                if (mejor) free(mejor);
                mejor = malloc(sizeof(t_hueco));
                mejor->base = h->base;
                mejor->tamanio = h->tamanio;
            }
        }
        free(h);
    }
    list_destroy(huecos);
    return mejor;

}

t_hueco* buscar_hueco_worst_fit(uint32_t tamanio){
    t_list* huecos = obtener_huecos_libres();
    t_hueco* peor = NULL;
    uint32_t mayor_dif = 0;
 
    for (int i = 0; i < list_size(huecos); i++) {
        t_hueco* h = list_get(huecos, i);
        if (h->tamanio >= tamanio) {
            uint32_t dif = h->tamanio - tamanio;
            if (dif >= mayor_dif) {
                mayor_dif = dif;
                if (peor) free(peor);
                peor = malloc(sizeof(t_hueco));
                peor->base = h->base;
                peor->tamanio = h->tamanio;
            }
        }
        free(h);
    }
    list_destroy(huecos);
    return peor;
}

static bool ordenar_seg_con_proc(void* a, void* b) {
    return ((t_seg_con_proc*)a)->seg->base < ((t_seg_con_proc*)b)->seg->base;
}

void compactar_memoria(void){
    log_info(logger, "## Inicio de compactacion.");

    t_list* todos = list_create();

    t_list* procesos = obtener_procesos_reales();
    for (int i = 0; i < list_size(procesos); i++) {
        t_proceso* proc = list_get(procesos, i);
        if (proc->contexto == NULL) continue;
        for (int j = 0; j < list_size(proc->contexto->tabla_segmentos); j++) {
            t_seg_con_proc* entry = malloc(sizeof(t_seg_con_proc));
            entry->proc = proc;
            entry->seg = list_get(proc->contexto->tabla_segmentos, j);
            list_add(todos, entry);
        }
    }
    list_destroy(procesos);

    list_sort(todos, ordenar_seg_con_proc);

    /* Antes de mover un solo byte: si lo que hay que empaquetar no entra en
     * la memoria fisica real, seguir de largo escribe mas alla del ultimo
     * stick (direcciones fisicas invalidas) y de paso pisa seg->base con
     * basura para el resto de la lista. Esto no deberia pasar nunca si el
     * control de admision de crear_segmento es correcto, pero si pasa (por
     * ejemplo, segmentos que quedaron colgados de un proceso que ya no
     * deberia contar), mejor abortar la compactacion sin tocar nada que
     * corromper memoria en silencio. */
    uint32_t total_a_compactar = 0;
    for (int i = 0; i < list_size(todos); i++) {
        total_a_compactar += ((t_seg_con_proc*) list_get(todos, i))->seg->limite;
    }

    uint32_t total_disponible = memoria_total_disponible();
    if (total_a_compactar > total_disponible) {
        log_error(logger,
            "## Compactacion abortada: %u bytes en segmentos activos superan los %u bytes de memoria fisica disponible",
            total_a_compactar, total_disponible);
        list_destroy_and_destroy_elements(todos, free);
        return;
    }

    uint32_t cursor = 0;

    for (int i = 0; i < list_size(todos); i++) {
        t_seg_con_proc* entry = list_get(todos, i);
        t_segmento* seg = entry->seg;
        uint32_t tamanio_seg = seg->limite;

        if (tamanio_seg == 0) {
            seg->base = cursor;
            continue;
        }

        void* buffer = malloc(tamanio_seg);

        if (leer_de_sticks(seg->base, tamanio_seg, buffer) < 0) {
            log_error(logger,
                "## Compactacion abortada: fallo la lectura del segmento %u (PID %u) en direccion %u",
                seg->id, entry->proc->PID, seg->base);
            free(buffer);
            list_destroy_and_destroy_elements(todos, free);
            return;
        }

        if (escribir_en_sticks(cursor, tamanio_seg, buffer) < 0) {
            log_error(logger,
                "## Compactacion abortada: fallo la escritura del segmento %u (PID %u) en direccion %u",
                seg->id, entry->proc->PID, cursor);
            free(buffer);
            list_destroy_and_destroy_elements(todos, free);
            return;
        }

        seg->base = cursor;
        free(buffer);

        cursor += seg->limite;
    }

    list_destroy_and_destroy_elements(todos, free);

    long delay_ms = config_get_long_value(config, "COMPACTION_DELAY");
    if (delay_ms > 0)
        usleep((unsigned int)delay_ms * 1000);

    log_info(logger, "## Fin de compactacion.");
}

int leer_bloque_swap(int fd_swap, uint32_t num_bloque, void* buffer) {
    if (swap_info == NULL) return -1;
    t_buffer* req = crear_buffer(sizeof(uint32_t));
    agregar_a_buffer(req, &num_bloque, sizeof(uint32_t));
    empaquetar(req, fd_swap, OPSWAP_READ);
 
    t_paquete* resp = recibir_paquete(fd_swap);
    if (resp == NULL) return -1;
    memcpy(buffer, resp->buffer->stream, swap_info->tamanio_bloque);
    eliminar_paquete(resp);
    return 0;
}
 
int escribir_bloque_swap(int fd_swap, uint32_t num_bloque, void* buffer) {
    if (swap_info == NULL) return -1;
    t_buffer* req = crear_buffer(sizeof(uint32_t) + swap_info->tamanio_bloque);
    agregar_a_buffer(req, &num_bloque, sizeof(uint32_t));
    agregar_a_buffer(req, buffer, swap_info->tamanio_bloque);
    empaquetar(req, fd_swap, OPSWAP_WRITE);
 
    t_paquete* resp = recibir_paquete(fd_swap);
    if (resp == NULL) return -1;
    eliminar_paquete(resp);
    return 0;
}
 
int asignar_un_bloque_swap() {
    if (swap_info == NULL) return -1;
 
    for (uint32_t i = 0; i < swap_info->cant_bloques; i++) {
        uint32_t idx = (swap_info->proximo_bloque_libre + i) % swap_info->cant_bloques;
        if (!swap_info->bitmap_bloques[idx]) {
            swap_info->bitmap_bloques[idx] = 1;
            swap_info->proximo_bloque_libre = (idx + 1) % swap_info->cant_bloques;
            return (int) idx;
        }
    }
    return -1;
}

int suspender_proceso(uint32_t pid) {
    t_proceso* proc = obtener_proceso(pid);
    if (proc == NULL || swap_info == NULL) return -1;
 
    t_list* tabla = proc->contexto->tabla_segmentos;
 
    t_dictionary* swap_segs = dictionary_create();
 
    for (int i = 0; i < list_size(tabla); i++) {
        t_segmento* seg = list_get(tabla, i);
        uint32_t tam = seg->limite;
        uint32_t cant_bloques = (tam + swap_info->tamanio_bloque - 1) / swap_info->tamanio_bloque;
 
        t_seg_swap_info* info = malloc(sizeof(t_seg_swap_info));
        info->seg_id = seg->id;
        info->cant_bloques = cant_bloques;
        info->tamanio = tam;
        info->bloques = malloc(sizeof(uint32_t) * cant_bloques);
 
        void* buffer = malloc(tam);
        if (leer_de_sticks(seg->base, tam, buffer) < 0) {
            log_error(logger, "PID: %u - No se pudo leer el segmento %u para suspenderlo", pid, seg->id);
            free(buffer);
            free(info->bloques);
            free(info);
            dictionary_destroy(swap_segs);
            return -1;
        }

        uint32_t bytes_restantes = tam;
        for (uint32_t b = 0; b < cant_bloques; b++) {
            int bloque_num = asignar_un_bloque_swap();
            if (bloque_num < 0) {
                free(buffer);
                free(info->bloques);
                free(info);
                return -1;
            }
            info->bloques[b] = (uint32_t) bloque_num;
 
            uint32_t bytes_en_bloque = bytes_restantes > swap_info->tamanio_bloque
                ? swap_info->tamanio_bloque : bytes_restantes;
 
            void* bloque_buf = calloc(swap_info->tamanio_bloque, 1);
            memcpy(bloque_buf, (uint8_t*)buffer + b * swap_info->tamanio_bloque, bytes_en_bloque);
            escribir_bloque_swap(swap_info->fd, info->bloques[b], bloque_buf);
            free(bloque_buf);
 
            bytes_restantes -= bytes_en_bloque;
        }
 
        free(buffer);
 
        char key[16];
        snprintf(key, sizeof(key), "%u", seg->id);
        dictionary_put(swap_segs, key, info);
    }
 
    for (int i = 0; i < list_size(tabla); i++) {
        t_segmento* seg = list_get(tabla, i);
        seg->base = 0;
        seg->limite = 0;
    }
 
    char pid_str[12];
    snprintf(pid_str, sizeof(pid_str), "%u_swap", pid);
    pthread_mutex_lock(&mutex_tabla_procesos);
    dictionary_put(tabla_procesos, pid_str, swap_segs);
    pthread_mutex_unlock(&mutex_tabla_procesos);
 
    return 0;
}

static int restaurar_segmentos_de_swap(t_proceso* proc, t_dictionary* swap_segs) {
    t_list* tabla = proc->contexto->tabla_segmentos;
    t_list* restaurados = list_create();
    bool falto_espacio = false;

    for (int i = 0; i < list_size(tabla); i++) {
        t_segmento* seg = list_get(tabla, i);
        char key[16];
        snprintf(key, sizeof(key), "%u", seg->id);

        t_seg_swap_info* info = (t_seg_swap_info*) dictionary_get(swap_segs, key);
        if (info == NULL) continue;

        t_hueco* hueco = seleccionar_hueco(info->tamanio);
        if (hueco == NULL) {
            falto_espacio = true;
            break;
        }

        seg->base = hueco->base;
        seg->limite = info->tamanio;
        free(hueco);

        void* buffer = malloc(info->tamanio);
        uint32_t bytes_restantes = info->tamanio;

        for (uint32_t b = 0; b < info->cant_bloques; b++) {
            void* bloque_buf = malloc(swap_info->tamanio_bloque);
            leer_bloque_swap(swap_info->fd, info->bloques[b], bloque_buf);

            uint32_t bytes_en_bloque = bytes_restantes > swap_info->tamanio_bloque
                ? swap_info->tamanio_bloque : bytes_restantes;
            memcpy((uint8_t*)buffer + b * swap_info->tamanio_bloque, bloque_buf, bytes_en_bloque);
            free(bloque_buf);
            bytes_restantes -= bytes_en_bloque;
        }

        escribir_en_sticks(seg->base, info->tamanio, buffer);
        free(buffer);

        list_add(restaurados, seg);
    }

    if (falto_espacio) {
        log_error(logger, "## Inicio rollback: PID %u, segmentos restaurados revertidos", proc->PID);

        for (int j = 0; j < list_size(restaurados); j++) {
            t_segmento* seg_restaurado = list_get(restaurados, j);
            seg_restaurado->base = 0;
            seg_restaurado->limite = 0;
        }
    }

    list_destroy(restaurados);
    return falto_espacio ? -1 : 0;
}

int dessuspender_proceso(uint32_t pid) {
    char pid_str[12];
    snprintf(pid_str, sizeof(pid_str), "%u_swap", pid);

    pthread_mutex_lock(&mutex_tabla_procesos);
    t_dictionary* swap_segs = (t_dictionary*) dictionary_get(tabla_procesos, pid_str);
    if (swap_segs == NULL) {
        pthread_mutex_unlock(&mutex_tabla_procesos);
        return -1;
    }

    t_proceso* proc = obtener_proceso(pid);
    if (proc == NULL) {
        pthread_mutex_unlock(&mutex_tabla_procesos);
        return -1;
    }

    t_list* tabla = proc->contexto->tabla_segmentos;

    uint32_t total_necesario = 0;
    for (int i = 0; i < list_size(tabla); i++) {
        t_segmento* seg = list_get(tabla, i);
        char key[16];
        snprintf(key, sizeof(key), "%u", seg->id);
        t_seg_swap_info* info = (t_seg_swap_info*) dictionary_get(swap_segs, key);
        if (info != NULL) total_necesario += info->tamanio;
    }

    if (total_necesario > 0 && !hay_espacio_total(total_necesario)) {
        pthread_mutex_unlock(&mutex_tabla_procesos);
        return -1;
    }

    if (restaurar_segmentos_de_swap(proc, swap_segs) < 0) {
        pthread_mutex_unlock(&mutex_tabla_procesos);

        if (solicitar_compactacion_KScheduler() != 0) {
            return -1;
        }
        pthread_mutex_lock(&mutex_compactacion);
        compactar_memoria();
        pthread_mutex_unlock(&mutex_compactacion);
        int res = notificar_fin_compactacion_KScheduler();

        pthread_mutex_lock(&mutex_tabla_procesos);

        swap_segs = (t_dictionary*) dictionary_get(tabla_procesos, pid_str);
        proc = obtener_proceso(pid);
        if (res < 0 || swap_segs == NULL || proc == NULL) {
            pthread_mutex_unlock(&mutex_tabla_procesos);
            return -1;
        }

        if (restaurar_segmentos_de_swap(proc, swap_segs) < 0) {
            pthread_mutex_unlock(&mutex_tabla_procesos);
            return -1;
        }
    }

    /* Entro todo: recien ahora se sueltan los bloques y la info de SWAP. */
    void liberar_swap_info_restaurado(void* value) {
        t_seg_swap_info* info = (t_seg_swap_info*) value;
        if (info == NULL) return;
        liberar_bloques_swap(info->bloques, info->cant_bloques);
        free(info->bloques);
        free(info);
    }

    dictionary_remove(tabla_procesos, pid_str);
    dictionary_destroy_and_destroy_elements(swap_segs, liberar_swap_info_restaurado);
    pthread_mutex_unlock(&mutex_tabla_procesos);

    return 0;
}


int finalizar_proceso(uint32_t pid) {
    pthread_mutex_lock(&mutex_tabla_procesos);
    t_proceso* proc = obtener_proceso(pid);
    if (proc == NULL) {
        pthread_mutex_unlock(&mutex_tabla_procesos);
        return -1;
    }

    char pid_swap_str[20];
    snprintf(pid_swap_str, sizeof(pid_swap_str), "%u_swap", pid);
    t_dictionary* swap_segs = (t_dictionary*) dictionary_get(tabla_procesos, pid_swap_str);
    if (swap_segs != NULL) {
        void liberar_swap_info(void* value) {
            t_seg_swap_info* info = (t_seg_swap_info*) value;
            if (info) {
                pthread_mutex_lock(&mutex_swap_info);
                liberar_bloques_swap(info->bloques, info->cant_bloques);
                pthread_mutex_unlock(&mutex_swap_info);
                free(info->bloques);
                free(info);
            }
        }
        dictionary_destroy_and_destroy_elements(swap_segs, liberar_swap_info);
        dictionary_remove(tabla_procesos, pid_swap_str);
    }
 
    liberar_proceso(proc);
    char pid_str[12];
    snprintf(pid_str, sizeof(pid_str), "%u", pid);
    dictionary_remove(tabla_procesos, pid_str);
    pthread_mutex_unlock(&mutex_tabla_procesos);
 
    return 0;
}


void liberar_bloques_swap(uint32_t* bloques, uint32_t cant_bloques) {
    if (swap_info == NULL) return;
    for (uint32_t i = 0; i < cant_bloques; i++) {
        if (bloques[i] < swap_info->cant_bloques) {
            swap_info->bitmap_bloques[bloques[i]] = 0;
        }
    }
}

int liberar_segmento(uint32_t pid, uint32_t seg_id) {
    pthread_mutex_lock(&mutex_tabla_procesos);
    t_proceso* proc = obtener_proceso(pid);
    if (proc == NULL) {
        pthread_mutex_unlock(&mutex_tabla_procesos);
        return -1;
    }
 
    t_list* tabla = proc->contexto->tabla_segmentos;
    for (int i = 0; i < list_size(tabla); i++) {
        t_segmento* seg = list_get(tabla, i);
        if (seg->id == seg_id) {
            list_remove(tabla, i);
            free(seg);
            pthread_mutex_unlock(&mutex_tabla_procesos);
            return 0;
        }
    }
    pthread_mutex_unlock(&mutex_tabla_procesos);
    return -1;
}

void liberar_proceso(t_proceso* proc) {
    if (proc == NULL) return;
    if (proc->ruta) free(proc->ruta);
    if (proc->instrucciones) {
        for (int i = 0; i < proc->cant_instrucciones; i++) {
            free(proc->instrucciones[i]);
        }
        free(proc->instrucciones);
    }
    if (proc->contexto) liberar_contexto(proc->contexto);
    free(proc);
}

void liberar_contexto(t_contexto* ctx) {
    if (ctx == NULL) return;
    if (ctx->tabla_segmentos != NULL) {
        list_destroy_and_destroy_elements(ctx->tabla_segmentos, free);
    }
    free(ctx);
}