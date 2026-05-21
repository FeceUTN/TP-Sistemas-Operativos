#ifndef PLANIFICACION_H_
#define PLANIFICACION_H_

#include<commons/collections/queue.h>
#include"utils/headers/serializacion.h"

int pid_counter = 0;
extern cola_new;
extern cola_ready;
extern socket_conexion;  // a kmem.

void planificador_largo();
void gestionar_creacion_proceso(char* path_proceso,int prioridad);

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
    int prioridad;
    char* path;
    Estado estado;
}t_pcb;

typedef enum{
    OP_INIT_PROC = 0
}t_codigoop_kmem;

typedef enum{
    ACEPTADO=0,
    DENEGADO
}t_cod_respuesta;



#endif