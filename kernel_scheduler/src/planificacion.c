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

}

// empiezo con el tratamiento de la syscall de creacion de procesos

void gestionar_creacion_proceso(char* path_proceso){
    t_pcb* pcb = mallos(sizeof(t_pcb));
    pcb->PID = pid_counter++;
    int pid_Asignado = pcb ->PID;

    //verificacion con k.mem

    pcb->estado=NEW;
    //y resto de elementos

    //mutex
    queue_push(cola_new,pcb);
    //mutex

    //sem de productor consumidor al plan
}