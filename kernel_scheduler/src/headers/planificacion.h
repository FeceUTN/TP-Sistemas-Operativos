#ifndef PLANIFICACION_H_
#define PLANIFICACION_H_

#include<commons/collections/queue.h>
#include"utils/headers/serializacion.h"
#include"utils/headers/cod_ops.h"
#include<pthread.h>

extern int pid_counter;
extern t_queue* cola_new;
extern t_queue* cola_ready;
extern int socket_conexion;  // a kmem.
extern t_list* lista_cpus;
extern t_config* config;
extern int quantum_rr;
extern t_queue* colas_multinivel;
extern int nivel_cmn;
extern t_log* logger;
extern char* desalojo_colas;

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

void gestionar_creacion_proceso(char* path_proceso, int prioridad);
void* planificador_largo();
void* planificador_corto();
void fifo();
void rr();
t_cpu* elegir_cpu_libre();
void mandar_proc_a_cpu(t_pcb* pcb, t_cpu* cpu);
void* correr_quantum(void* arg);

#endif