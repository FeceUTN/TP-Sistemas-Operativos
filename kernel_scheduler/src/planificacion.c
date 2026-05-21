#include "headers/planificacion.h"
extern pid_counter;

void planificador_largo(){
    // aviso de creacion de nuevo proceso

    //mutex a cola new
    t_pcb* pcb = queue_pop(cola_new);
    //mutex

    pcb->estado = READY;

    //mutex
    queue_push(cola_ready,pcb);
    //mutex

} //listo

// empiezo con el tratamiento de la syscall de creacion de procesos

void gestionar_creacion_proceso(char* path_proceso, int prioridad){

    //mutex
    pid_counter++; // lo pongo asi por la concurrencia
    int pid_asign=pid_counter;
    //mutex

    t_buffer* buffer = malloc(sizeof(t_buffer));
    int length_path = strlen(path_proceso)+1;
    buffer->size = sizeof(uint32_t) + sizeof(int) + length_path;
    buffer->stream = malloc(buffer->size);

    int offset = 0;
    memcpy(buffer->stream+offset, &pid_asign,sizeof(uint32_t));
    offset+=sizeof(uint32_t);
    memcpy(buffer->stream + offset, &length_path, sizeof(int));
    offset+=sizeof(uint32_t);
    memcpy(buffer->stream + offset, path_proceso, length_path);

    empaquetar(buffer, socket_conexion, OP_INIT_PROC);

    int respuesta;
    int bytes = recv(buffer, &respuesta, sizeof(int),MSG_WAITALL); 

    if(bytes<0){
        // log error
        return;
    }

    if(respuesta!=ACEPTADO){
        //log error
        return;
    }

    t_pcb* pcb = malloc(sizeof(t_pcb));
    pcb->estado=NEW;
    pcb->PID=pid_asign;
    pcb->path=path_proceso; //rev
    pcb->prioridad = prioridad;
    //y resto de elementos (si hay)

    //log

    //mutex
    queue_push(cola_new,pcb);
    //mutex

    //sem de productor consumidor al plan.larg
}

