#ifndef PLANIFICACION_H_
#define PLANIFICACION_H_

#include<commons/collections/queue.h>

int pid_counter = 0;
extern cola_new;
extern cola_ready;

void planificador_largo();
void gestionar_creacion_proceso(char* path_proceso);

typedef enum{
    NEW = 0,
    READY,
    BLOCKED,
    SUSP_BLOCKED,
    SUSP_READY,
    EXIT
}Estado;

typedef struct
{
    int PID;
    Estado estado;
}t_pcb;

#endif