#include "headers/operaciones.h"

int cargarInstrucciones(t_proceso* proc) {
    FILE* archivo = fopen(proc->ruta, "r");
    if (archivo == NULL) return -1;

    char* linea = NULL;
    size_t capacidad = 0;
    ssize_t leidos;

    proc->instrucciones = NULL;
    proc->cant_instrucciones = 0;

    while ((leidos = getline(&linea, &capacidad, archivo)) != -1) {
        if (leidos > 0 && linea[leidos - 1] == '\n') {
            linea[leidos - 1] = '\0';
        }

        char** temporal = realloc(proc->instrucciones, sizeof(char*) * (proc->cant_instrucciones + 1));
        if (temporal == NULL) {
            fclose(archivo);
            free(linea);
            return -1;
        }
        
        proc->instrucciones = temporal;
        proc->instrucciones[proc->cant_instrucciones] = strdup(linea);
        proc->cant_instrucciones++;
    }

    free(linea);
    fclose(archivo);
    return 0;
}

char* obtenerInstruccion(t_proceso* proc, uint32_t pc){
    if (proc != NULL && pc < proc->cant_instrucciones) {
        return proc->instrucciones[pc];
    }
    return NULL;
}

void enviar_instruccion_proceso(int cliente_fd, t_proceso* proceso, uint32_t pc) {
    char* instruccion = obtenerInstruccion(proceso, pc);
    
    int resultado;
    uint32_t len;
    
    if (instruccion == NULL) {
        resultado = -1;
        len = 0;
    } else {
        resultado = 0;
        len = strlen(instruccion) + 1;
    }

    long instruction_delay = config_get_long_value(config, "INSTRUCTION_DELAY");
    if (instruction_delay > 0) {
        usleep((unsigned int)instruction_delay * 1000);
    }

    uint32_t tamanio_total = sizeof(int) + sizeof(uint32_t) + (resultado == 0 ? len : 0);
    t_buffer* buffer = crear_buffer(tamanio_total);

    agregar_a_buffer(buffer, &resultado, sizeof(int));
    agregar_a_buffer(buffer, &len, sizeof(uint32_t));
    if (resultado == 0) {
        agregar_a_buffer(buffer, instruccion, len);
    }

    empaquetar(buffer, cliente_fd, OP_FETCH_INSTRUCCION);

    if (resultado == 0) {
        log_info(logger, "## PID: %u - Obtener instruccion: %u - Instruccion: %s", 
                 proceso->PID, pc, instruccion);
    }
}

void enviar_contexto_proceso(int cliente_fd, t_proceso* proceso) {
    t_contexto* ctx = proceso->contexto;
 
    uint32_t num_segs = list_size(ctx->tabla_segmentos);
    uint32_t tamanio = sizeof(uint32_t)
                     + sizeof(uint32_t)
                     + sizeof(uint8_t) * 4
                     + sizeof(uint32_t) * 4
                     + sizeof(uint32_t) * 2
                     + sizeof(uint32_t)
                     + num_segs * (sizeof(uint32_t) * 3);
 
    t_buffer* buf = crear_buffer(tamanio);
 
    agregar_a_buffer(buf, &proceso->PID, sizeof(uint32_t));
    agregar_a_buffer(buf, &ctx->PC, sizeof(uint32_t));
 
    agregar_a_buffer(buf, &ctx->AX, sizeof(uint8_t));
    agregar_a_buffer(buf, &ctx->BX, sizeof(uint8_t));
    agregar_a_buffer(buf, &ctx->CX, sizeof(uint8_t));
    agregar_a_buffer(buf, &ctx->DX, sizeof(uint8_t));
 
    agregar_a_buffer(buf, &ctx->EAX, sizeof(uint32_t));
    agregar_a_buffer(buf, &ctx->EBX, sizeof(uint32_t));
    agregar_a_buffer(buf, &ctx->ECX, sizeof(uint32_t));
    agregar_a_buffer(buf, &ctx->EDX, sizeof(uint32_t));
 
    agregar_a_buffer(buf, &ctx->SI, sizeof(uint32_t));
    agregar_a_buffer(buf, &ctx->DI, sizeof(uint32_t));
 
    agregar_a_buffer(buf, &num_segs, sizeof(uint32_t));
    for (uint32_t i = 0; i < num_segs; i++) {
        t_segmento* seg = list_get(ctx->tabla_segmentos, i);
        agregar_a_buffer(buf, &seg->id, sizeof(uint32_t));
        agregar_a_buffer(buf, &seg->base, sizeof(uint32_t));
        agregar_a_buffer(buf, &seg->limite, sizeof(uint32_t));
    }
 
    empaquetar(buf, cliente_fd, OP_CONTEXT_RESPONSE);
}
 
void actualizar_contexto_proceso(t_proceso* proceso, void* datos_contexto) {
    t_contexto* ctx = proceso->contexto;
    uint8_t* ptr = (uint8_t*) datos_contexto;
    uint32_t pid_recibido;
 
    memcpy(&pid_recibido, ptr, sizeof(uint32_t)); ptr += sizeof(uint32_t);
    memcpy(&ctx->PC, ptr, sizeof(uint32_t)); ptr += sizeof(uint32_t);
 
    memcpy(&ctx->AX, ptr, sizeof(uint8_t)); ptr += sizeof(uint8_t);
    memcpy(&ctx->BX, ptr, sizeof(uint8_t)); ptr += sizeof(uint8_t);
    memcpy(&ctx->CX, ptr, sizeof(uint8_t)); ptr += sizeof(uint8_t);
    memcpy(&ctx->DX, ptr, sizeof(uint8_t)); ptr += sizeof(uint8_t);
 
    memcpy(&ctx->EAX, ptr, sizeof(uint32_t)); ptr += sizeof(uint32_t);
    memcpy(&ctx->EBX, ptr, sizeof(uint32_t)); ptr += sizeof(uint32_t);
    memcpy(&ctx->ECX, ptr, sizeof(uint32_t)); ptr += sizeof(uint32_t);
    memcpy(&ctx->EDX, ptr, sizeof(uint32_t)); ptr += sizeof(uint32_t);
 
    memcpy(&ctx->SI, ptr, sizeof(uint32_t)); ptr += sizeof(uint32_t);
    memcpy(&ctx->DI, ptr, sizeof(uint32_t)); ptr += sizeof(uint32_t);
 
    uint32_t num_segs;
    memcpy(&num_segs, ptr, sizeof(uint32_t)); ptr += sizeof(uint32_t);
 
    list_destroy_and_destroy_elements(ctx->tabla_segmentos, free);
    ctx->tabla_segmentos = list_create();
 
    for (uint32_t i = 0; i < num_segs; i++) {
        t_segmento* seg = malloc(sizeof(t_segmento));
        memcpy(&seg->id, ptr, sizeof(uint32_t)); ptr += sizeof(uint32_t);
        memcpy(&seg->base, ptr, sizeof(uint32_t)); ptr += sizeof(uint32_t);
        memcpy(&seg->limite, ptr, sizeof(uint32_t)); ptr += sizeof(uint32_t);
        list_add(ctx->tabla_segmentos, seg);
    }
}


uint32_t traducir_direccion_logica(t_proceso* proc, uint32_t dir_logica, uint32_t tamanio) {
    if (proc == NULL || proc->contexto == NULL) return UINT32_MAX;
 
    uint32_t offset = 0;
    for (int i = 0; i < list_size(proc->contexto->tabla_segmentos); i++) {
        t_segmento* seg = list_get(proc->contexto->tabla_segmentos, i);
        if (dir_logica >= offset && dir_logica < offset + seg->limite) {
            uint32_t offset_en_seg = dir_logica - offset;
            if (offset_en_seg + tamanio > seg->limite) return UINT32_MAX;
            return seg->base + offset_en_seg;
        }
        offset += seg->limite;
    }
    return UINT32_MAX;
}

int lectura(uint32_t pid, uint32_t direccion_logica, size_t size, void* buffer_destino) {
    t_proceso* proc = obtener_proceso(pid);
    if (proc == NULL) return -1;
 
    uint32_t dir_fisica = traducir_direccion_logica(proc, direccion_logica, (uint32_t)size);
    if (dir_fisica == UINT32_MAX) return -1;
 
    log_info(logger, "## PID: %u - Lectura - Dir. Fisica: %u - Tamanio: %zu", pid, dir_fisica, size);
 
    return leer_de_sticks(dir_fisica, size, buffer_destino);

}

int escritura(uint32_t pid, uint32_t direccion_logica, size_t size, void* buffer_origen) {
    t_proceso* proc = obtener_proceso(pid);
    if (proc == NULL) return -1;
 
    uint32_t dir_fisica = traducir_direccion_logica(proc, direccion_logica, (uint32_t)size);
    if (dir_fisica == UINT32_MAX) return -1;
 
    log_info(logger, "## PID: %u - Escritura - Dir. Fisica: %u - Tamanio: %zu", pid, dir_fisica, size);
 
    return escribir_en_sticks(dir_fisica, size, buffer_origen);
}

static t_memory_stick* stick_para_dir(uint32_t dir, uint32_t* offset_local) {
    for (int i = 0; i < list_size(lista_memory_sticks); i++) {
        t_memory_stick* s = list_get(lista_memory_sticks, i);
        if (dir >= s->base_global && dir < s->base_global + s->tamanio) {
            *offset_local = dir - s->base_global;
            return s;
        }
    }
    return NULL;
}

int leer_de_sticks(uint32_t dir_fisica, size_t size, void* buffer_destino) {
    if (size == 0 || buffer_destino == NULL) return -1;
 
    size_t restante = size;
    size_t leido = 0;
 
    while (restante > 0) {
        uint32_t offset_local;
        t_memory_stick* stick = stick_para_dir(dir_fisica + (uint32_t)leido, &offset_local);
        if (stick == NULL) {
            log_error(logger, "Direccion fisica %u fuera de rango", dir_fisica + (uint32_t)leido);
            return -1;
        }
 
        uint32_t disponible = stick->tamanio - offset_local;
        uint32_t a_leer = (restante < disponible) ? (uint32_t)restante : disponible;
 
        t_buffer* req = crear_buffer(sizeof(uint32_t) * 2);
        agregar_a_buffer(req, &offset_local, sizeof(uint32_t));
        agregar_a_buffer(req, &a_leer, sizeof(uint32_t));
        empaquetar(req, stick->fd, OPCPU_READ);
 
        t_paquete* resp = recibir_paquete(stick->fd);
        if (resp == NULL) {
            log_error(logger, "Error: Memory Stick desconectado durante lectura.");
            close(stick->fd);
            pthread_mutex_lock(&mutex_lista_sticks);
            list_remove_element(lista_memory_sticks, stick);
            free(stick);
            pthread_mutex_unlock(&mutex_lista_sticks);
            notificar_memoria_corrupta();
            return -1;
        }
 
        memcpy((char*)buffer_destino + leido, resp->buffer->stream, a_leer);
        eliminar_paquete(resp);
 
        leido += a_leer;
        restante -= a_leer;
    }
    return 0;
}

int escribir_en_sticks(uint32_t dir_fisica, size_t size, void* buffer_origen) {
    if (size == 0 || buffer_origen == NULL) return -1;
 
    size_t restante = size;
    size_t escrito = 0;
 
    while (restante > 0) {
        uint32_t offset_local;
        t_memory_stick* stick = stick_para_dir(dir_fisica + (uint32_t)escrito, &offset_local);
        if (stick == NULL) {
            log_error(logger, "Direccion fisica %u fuera de rango", dir_fisica + (uint32_t)escrito);
            return -1;
        }
 
        uint32_t disponible  = stick->tamanio - offset_local;
        uint32_t a_escribir  = (restante < disponible) ? (uint32_t)restante : disponible;
 
        uint32_t payload = sizeof(uint32_t) * 2 + a_escribir;
        t_buffer* req    = crear_buffer(payload);
        agregar_a_buffer(req, &offset_local, sizeof(uint32_t));
        agregar_a_buffer(req, &a_escribir,   sizeof(uint32_t));
        agregar_a_buffer(req, (char*)buffer_origen + escrito, a_escribir);
        empaquetar(req, stick->fd, OPCPU_WRITE);
 
        t_paquete* resp = recibir_paquete(stick->fd);
        if (resp == NULL) {
            log_error(logger, "Error: Memory Stick desconectado durante escritura.");
            close(stick->fd);
            pthread_mutex_lock(&mutex_lista_sticks);
            list_remove_element(lista_memory_sticks, stick);
            free(stick);
            pthread_mutex_unlock(&mutex_lista_sticks);
            notificar_memoria_corrupta();
            return -1;
        }
        eliminar_paquete(resp);
 
        escrito  += a_escribir;
        restante -= a_escribir;
    }
    return 0;
}