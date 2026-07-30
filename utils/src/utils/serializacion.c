#include "headers/serializacion.h"

t_paquete* recibir_paquete(int cliente_fd) {
    t_paquete* paquete = malloc(sizeof(t_paquete));
    paquete->buffer = malloc(sizeof(t_buffer));
    paquete->buffer->stream = NULL;
    paquete->buffer->offset = 0;

    ssize_t bytes;

    bytes = recv(cliente_fd, &(paquete->codigo_operacion), sizeof(uint32_t), MSG_WAITALL);
    if (bytes != sizeof(uint32_t)) {
        free(paquete->buffer);
        free(paquete);
        return NULL;
    }

    bytes = recv(cliente_fd, &(paquete->buffer->size), sizeof(uint32_t), MSG_WAITALL);
    if (bytes != sizeof(uint32_t)) {
        free(paquete->buffer);
        free(paquete);
        return NULL;
    }

    if (paquete->buffer->size > 0) {
        paquete->buffer->stream = malloc(paquete->buffer->size);
        bytes = recv(cliente_fd, paquete->buffer->stream, paquete->buffer->size, MSG_WAITALL);
        
        if (bytes != paquete->buffer->size) {
            free(paquete->buffer->stream);
            free(paquete->buffer);
            free(paquete);
            return NULL;
        }
    }

    return paquete;
}

void empaquetar(t_buffer* buffer, int cliente_fd, int cod_op) {
    t_paquete* paquete = malloc(sizeof(t_paquete));
    
    paquete->codigo_operacion = (uint32_t)cod_op;
    paquete->buffer = buffer;

    void* a_enviar = malloc(buffer->size + sizeof(uint32_t) + sizeof(uint32_t));
    int offset = 0;

    memcpy((char*)a_enviar + offset, &(paquete->codigo_operacion), sizeof(uint32_t));
    offset += sizeof(uint32_t);
    
    memcpy((char*)a_enviar + offset, &(paquete->buffer->size), sizeof(uint32_t));
    offset += sizeof(uint32_t);
    
    if (buffer->size > 0) {
        memcpy((char*)a_enviar + offset, paquete->buffer->stream, paquete->buffer->size);
    }

    send(cliente_fd, a_enviar, buffer->size + sizeof(uint32_t) + sizeof(uint32_t), MSG_NOSIGNAL);
    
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

t_paquete_proceso* desempaquetar_proceso(t_paquete* paquete) {
    t_paquete_proceso* paquete_proc = malloc(sizeof(t_paquete_proceso));

    int offset = 0;
    int length_path = 0;
    
    memcpy(&length_path, (char*)paquete->buffer->stream + offset, sizeof(int));
    offset += sizeof(int);
    
    char* path = malloc(length_path);
    memcpy(path, (char*)paquete->buffer->stream + offset, length_path);
    offset += length_path;
    
    int prioridad;
    memcpy(&prioridad, (char*)paquete->buffer->stream + offset, sizeof(int));

    paquete_proc->path = path;
    paquete_proc->prioridad = prioridad;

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