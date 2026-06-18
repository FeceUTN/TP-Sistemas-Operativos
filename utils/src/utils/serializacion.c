#include "headers/serializacion.h"

t_paquete* recibir_paquete(int cliente_fd) {
    t_paquete* paquete = malloc(sizeof(t_paquete));
    paquete->buffer = malloc(sizeof(t_buffer));
    paquete->buffer->stream = NULL;

    ssize_t bytes;

    bytes = recv(cliente_fd, &(paquete->codigo_operacion), sizeof(uint8_t), 0);
    if (bytes != sizeof(uint8_t)) {
        free(paquete->buffer);
        free(paquete);
        return NULL;
    }

    bytes = recv(cliente_fd, &(paquete->buffer->size), sizeof(uint32_t), 0);
    if (bytes != sizeof(uint32_t)) {
        free(paquete->buffer);
        free(paquete);
        return NULL;
    }

    if (paquete->buffer->size > 0) {
        paquete->buffer->stream = malloc(paquete->buffer->size);
        bytes = recv(cliente_fd, paquete->buffer->stream, paquete->buffer->size, 0);
        
        if (bytes != paquete->buffer->size) {
            free(paquete->buffer->stream);
            free(paquete->buffer);
            free(paquete);
            return NULL;
        }
    }

    return paquete;
}

void empaquetar(t_buffer* buffer,int cliente_fd, int cod_op){ // se empaqueta y se envia
    t_paquete* paquete = malloc(sizeof(t_paquete));
    
    paquete->codigo_operacion = (uint8_t)cod_op;
    paquete->buffer= buffer;

    void* a_enviar = malloc(buffer->size + sizeof(uint8_t) + sizeof(uint32_t));
    int offset = 0;

    memcpy((char*)a_enviar+offset,&(paquete->codigo_operacion),sizeof(uint8_t));
    offset += sizeof(uint8_t);
    memcpy((char*)a_enviar+offset,&(paquete->buffer->size),sizeof(uint32_t));
    offset+=sizeof(uint32_t);
    memcpy((char*)a_enviar + offset, paquete->buffer->stream, paquete->buffer->size);

    send(cliente_fd,a_enviar,buffer->size + sizeof(uint8_t) + sizeof(uint32_t), MSG_NOSIGNAL); // se envia, revisar el flag si esta bien
    free(a_enviar);
    eliminar_paquete(paquete);
}

void eliminar_paquete(t_paquete* paquete){
    if(!paquete){
        return;
    }
    if(paquete->buffer){
        free(paquete->buffer->stream);
        free(paquete->buffer); 
    }
    free(paquete);
}

t_paquete_proceso* desempaquetar_proceso(t_paquete* paquete){

    t_paquete_proceso* paquete_proc = malloc(sizeof(t_paquete_proceso));

    int offset = 0;
    int length_path = 0;
    memcpy(&length_path, paquete->buffer->stream + offset,length_path);
    char* path = malloc(length_path);
    int prioridad;
    memcpy(&prioridad, paquete->buffer->stream + offset,sizeof(int));

    paquete_proc->path = path; // Hay una funcion que te lo copiaba exactamente TODO: BUscar
    paquete_proc->prioridad=prioridad;

    free(path);
    return paquete_proc;
}

t_buffer* crear_buffer(uint32_t size) {
    t_buffer* b=malloc(sizeof(t_buffer));
    b->size=size;
    b->offset=0;
    b->stream=(size>0) ? malloc(size):NULL;
    return b;
}

void agregar_a_buffer(t_buffer* buffer, void* dato, uint32_t size) {
    memcpy((char*)buffer->stream + buffer->offset, dato, size);
    buffer->offset+=size;
}

void leer_de_buffer(t_buffer* buffer, void* destino, uint32_t size) {
    memcpy(destino, (char*)buffer->stream + buffer->offset, size);
    buffer->offset+=size;
}

t_buffer* crear_buffer_dinamico(void) {
    t_buffer* buffer = malloc(sizeof(t_buffer));
    buffer->size = 0;
    buffer->offset = 0;
    buffer->stream = NULL;
    return buffer;
}

void buffer_agregar_uint8(t_buffer* buffer, uint8_t valor) {
    buffer->stream = realloc(buffer->stream, buffer->size + sizeof(uint8_t));
    memcpy(buffer->stream + buffer->size, &valor, sizeof(uint8_t));
    buffer->size += sizeof(uint8_t);
}

void buffer_agregar_uint32(t_buffer* buffer, uint32_t valor) {
    buffer->stream = realloc(buffer->stream, buffer->size + sizeof(uint32_t));
    memcpy(buffer->stream + buffer->size, &valor, sizeof(uint32_t));
    buffer->size += sizeof(uint32_t);
}

void buffer_agregar_string(t_buffer* buffer, const char* string) {
    uint32_t len = strlen(string) + 1; // incluye '\0'
    buffer_agregar_uint32(buffer, len);
    buffer->stream = realloc(buffer->stream, buffer->size + len);
    memcpy(buffer->stream + buffer->size, string, len);
    buffer->size += len;
}

uint8_t buffer_leer_uint8(t_buffer* buffer) {
    uint8_t valor;
    memcpy(&valor, buffer->stream + buffer->offset, sizeof(uint8_t));
    buffer->offset += sizeof(uint8_t);
    return valor;
}

uint32_t buffer_leer_uint32(t_buffer* buffer) {
    uint32_t valor;
    memcpy(&valor, buffer->stream + buffer->offset, sizeof(uint32_t));
    buffer->offset += sizeof(uint32_t);
    return valor;
}

char* buffer_leer_string(t_buffer* buffer) {
    uint32_t len = buffer_leer_uint32(buffer);
    char* string = malloc(len);
    memcpy(string, buffer->stream + buffer->offset, len);
    buffer->offset += len;
    return string;
}

t_buffer* serializar_contexto(contexto_ejecucion_t* ctx) {
    t_buffer* buffer = crear_buffer_dinamico();

    buffer_agregar_uint32(buffer, ctx->pid);
    buffer_agregar_uint32(buffer, ctx->registros.pc);

    buffer_agregar_uint8(buffer, ctx->registros.ax);
    buffer_agregar_uint8(buffer, ctx->registros.bx);
    buffer_agregar_uint8(buffer, ctx->registros.cx);
    buffer_agregar_uint8(buffer, ctx->registros.dx);

    buffer_agregar_uint32(buffer, ctx->registros.eax);
    buffer_agregar_uint32(buffer, ctx->registros.ebx);
    buffer_agregar_uint32(buffer, ctx->registros.ecx);
    buffer_agregar_uint32(buffer, ctx->registros.edx);

    buffer_agregar_uint32(buffer, ctx->registros.si);
    buffer_agregar_uint32(buffer, ctx->registros.di);

    return buffer;
}

void deserializar_contexto(t_buffer* buffer, contexto_ejecucion_t* ctx) {
    ctx->pid = buffer_leer_uint32(buffer);
    ctx->registros.pc = buffer_leer_uint32(buffer);

    ctx->registros.ax = buffer_leer_uint8(buffer);
    ctx->registros.bx = buffer_leer_uint8(buffer);
    ctx->registros.cx = buffer_leer_uint8(buffer);
    ctx->registros.dx = buffer_leer_uint8(buffer);

    ctx->registros.eax = buffer_leer_uint32(buffer);
    ctx->registros.ebx = buffer_leer_uint32(buffer);
    ctx->registros.ecx = buffer_leer_uint32(buffer);
    ctx->registros.edx = buffer_leer_uint32(buffer);

    ctx->registros.si = buffer_leer_uint32(buffer);
    ctx->registros.di = buffer_leer_uint32(buffer);
}
