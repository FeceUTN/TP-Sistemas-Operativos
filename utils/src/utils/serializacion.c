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
    int length_path;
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
