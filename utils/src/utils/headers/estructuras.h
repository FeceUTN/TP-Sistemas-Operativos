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

typedef enum{
    MEM_OP_LECTURA = 0,
    MEM_OP_ESCRITURA
}t_sentido_mem_op;

typedef struct{
    int PID;
    int prioridad;
    char* path;
    Estado estado;
    int prioridad_original;
    time_t momento_suspension;
    char* mutex_esperado;
    uint64_t block_seq;
    bool alloc_pendiente;
    int  alloc_seg_id;
    int  alloc_tam;

    /* Operacion de IO sobre memoria diferida por suspension: si el proceso
     * se suspende mientras esta BLOCKED en STDIN/STDOUT, sus segmentos se
     * mueven a SWAP y la operacion no puede ejecutarse hasta que se lo
     * des-suspenda (ver evaluar_des_suspension). */
    bool mem_op_pendiente;
    t_sentido_mem_op mem_op_sentido;
    uint32_t mem_op_direccion;
    int mem_op_tamanio;
    void* mem_op_buffer;   // ESCRITURA: copia propia de los datos a escribir
    int mem_op_socket_io;  // LECTURA: socket del modulo IO al que avisar el resultado

    /* block_seq vigente al momento de despachar un OPKM_WRITE (STDIN, directo
     * o diferido). Como OPKM_RESPUESTA_WRITE_OK solo trae el PID, esta es la
     * unica forma de detectar una confirmacion tardia que ya no corresponde
     * al bloqueo actual del proceso (ver finalizar_operacion_io_y_ready). */
    uint64_t block_seq_op_mem;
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
    uint32_t direccion_logica;
    int tamanio;
    uint64_t block_seq_pedido; // block_seq del pcb al momento de crear el pedido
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