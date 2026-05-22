#ifndef PLANIFICACION_H_
#define PLANIFICACION_H_

#include<commons/collections/queue.h>
#include"utils/headers/serializacion.h"

int pid_counter = 0;
extern cola_new;
extern cola_ready;
extern socket_conexion;  // a kmem.
extern lista_cpus;
extern config;
extern quantum_rr;

void planificador_largo();
void gestionar_creacion_proceso(char* path_proceso,int prioridad);

typedef enum{
    NEW = 0,
    READY,
    EXEC,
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
    OPKM_INIT_PROC
}t_codigoop_kmem;

typedef enum{
    OPCPU_SEND_PROC
}t_codigoop_cpu;

typedef enum{
    ACEPTADO,
    DENEGADO
}t_cod_respuesta;

typedef struct{
    int cpu_id;
    int socket;
    bool ocupada;
    t_pcb* pcb_actual;
}t_cpu; // en el anterior tp tenia un semaforo para avisos mas rapidos. REvisar

typedef struct{
    t_cpu* cpu;
    int pid;
}t_args_timer;



#endif