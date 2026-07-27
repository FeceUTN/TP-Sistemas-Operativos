#ifndef CPU_STRUCTS_H_
#define CPU_STRUCTS_H_

#include <stdint.h>
#include <stdbool.h>
#include <pthread.h>

typedef struct {
    uint32_t pc;    
    uint8_t  ax;
    uint8_t  bx;
    uint8_t  cx;
    uint8_t  dx;
    uint32_t eax;
    uint32_t ebx;
    uint32_t ecx;
    uint32_t edx;
    uint32_t si;
    uint32_t di;
} cpu_registros_t;

//Entrada de la tabla de segmentos (la misma info que maneja Kernel Memory)
typedef struct {
    uint32_t id;
    uint32_t base;
    uint32_t limite;
} cpu_segmento_t;

//Contexto para devolver
typedef struct{
    uint32_t pid;
    cpu_registros_t registros;
    cpu_segmento_t* segmentos;
    uint32_t cant_segmentos;
}contexto_ejecucion_t;

#define MAX_ARGUMENTOS 3
#define MAX_LARGO_ARGS 64

typedef struct {
    int opcode;
    int argc;
    char args[MAX_ARGUMENTOS][MAX_LARGO_ARGS];
    char instruccion_str[256];
}instruccion_t;

//operaciones de ejecucion
typedef enum {
    INST_NOOP = 0,
    INST_SET,
    INST_SUM,
    INST_SUB,
    INST_JNZ,
    INST_MOV_IN,
    INST_MOV_OUT,
    INST_COPY_MEM,
    INST_MUTEX_CREATE,
    INST_MUTEX_LOCK,
    INST_MUTEX_UNLOCK,
    INST_MEM_ALLOC,
    INST_MEM_FREE,
    INST_SLEEP,
    INST_STDOUT,
    INST_STDIN,
    INST_INIT_PROC,
    INST_EXIT,
    INST_UNKNOWN
} opcode_instruccion;

//resultados de operaciones
typedef enum {
    RESULTADO_CONTINUAR,
    RESULTADO_SYSCALL,
    RESULTADO_EXIT,
    RESULTADO_PC_MODIFICADO,
    RESULTADO_SEG_FAULT,
} resultado_ejecucion;

//en caso de syscall 
typedef struct {
    int tipo;                           // tipo_syscall del protocolo
    char args[MAX_ARGUMENTOS][MAX_LARGO_ARGS];   // argumentos de la syscall
    int argc;
} info_syscall_t;


//Para guardar el estado de una instancia de CPU
typedef struct {
    
    char* cpu_id;                      

    int fd_dispatch;
    int fd_interrupt;
    int fd_kernel_memory;

    uint32_t segment_max_size;

    contexto_ejecucion_t contexto;
    bool ejecutando;                    
    bool interrupt_pendiente;           
    uint32_t interrupt_pid;            
    pthread_mutex_t mutex_interrupt;    
    info_syscall_t ultima_syscall;

} cpu_state_t;

#endif 