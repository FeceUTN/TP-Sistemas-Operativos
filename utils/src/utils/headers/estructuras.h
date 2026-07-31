#ifndef UTILS_ESTRUCTURAS_H
#define UTILS_ESTRUCTURAS_H

// tenia problemas con las estructuras entre conexion y planificacion, por lo tanto decidi moverlo aca
// se puede usar para otros modulos tmb

#include"cod_ops.h"
#include<commons/collections/queue.h>
#include"serializacion.h"
#include<pthread.h>
#include<stdbool.h>
#include<stdint.h>
#include<time.h>

typedef enum{
    NEW = 0,
    READY,
    EXEC,
    BLOCKED,
    SUSP_BLOCKED,
    SUSP_READY,
    EXIT
}Estado;

typedef struct{
    int PID;
    int prioridad;
    char* path;
    Estado estado;
    int prioridad_original;
    time_t momento_suspension;
    char* mutex_esperado;
    /* Identifica el episodio de bloqueo actual. Se incrementa en CADA transicion
     * hacia BLOCKED. El timer de suspension se queda con una copia y solo actua
     * si sigue coincidiendo: sin esto, un timer viejo (de un bloqueo ya
     * terminado) suspendia al proceso durante un bloqueo posterior, antes de
     * cumplirse SUSPENSION_TIMEOUT. Mismo criterio que cpu->generacion en
     * correr_quantum(). */
    uint64_t block_seq;
    /* MEM_ALLOC que quedo esperando memoria: cuando no hay espacio el proceso se
     * bloquea en vez de finalizar, y el planificador de mediano plazo reintenta
     * la creacion del segmento del lado del Kernel (la CPU ya incremento el PC,
     * asi que la instruccion no se re-ejecuta). */
    bool alloc_pendiente;
    int  alloc_seg_id;
    int  alloc_tam;
}t_pcb;

typedef struct{
    int cpu_id;
    int socket;
    int socket_interrupt;
    bool ocupada;
    bool conectada;
    int  motivo_interrupcion;
    uint64_t generacion;
    t_pcb* pcb_actual;
    bool en_espera_kmem;
}t_cpu;

typedef struct{
    t_cpu* cpu;
    int pid;
    uint64_t generacion;
}t_args_timer;

/* Argumentos del timer de SUSPENSION_TIMEOUT: ademas del PID lleva el episodio
 * de bloqueo que lo origino, para no suspender por un bloqueo ya terminado. */
typedef struct{
    int pid;
    uint64_t block_seq;
}t_args_suspension;

typedef enum{
    PETICION_IO_GENERICA,
    PETICION_IO_STDIN,
    PETICION_IO_STDOUT
} t_tipo_peticion_io;

typedef struct{
    t_pcb* pcb;
    t_tipo_peticion_io tipo;
    int unidades_de_trabajo;
    uint32_t direccion_fisica;
    int tamanio;
}t_peticion_io;

typedef struct{
    int socket;
    char* nombre;
    bool ocupada;
    t_queue* cola_peticiones;
    t_peticion_io* peticion_actual;
}t_io;
typedef struct{
    char* nombre;
    int instancias;
    t_queue* cola_bloqueados;
    pthread_mutex_t mutex_recursos;
    t_pcb* duenio;
}t_recurso;

#endif