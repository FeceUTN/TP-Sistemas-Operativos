#ifndef COD_OPS_H_
#define COD_OPS_H_

typedef enum{
    CPU,
    KSCHEDULER,
    MSTICK,
    SWAP
} modulo;

//motivos de desalojo al scheduler
typedef enum {
    MOTIVO_SYSCALL = 80,
    MOTIVO_FIN_QUANTUM,
    MOTIVO_EXIT,
} motivo_desalojo;

//codigos de operacion entre ks y cpu
typedef enum {
    OP_DISPATCH_PROCESO = 40,    //pid a ejecutar
    OP_SYSCALL,                  //syscall realizada por el proceso
    OP_EXIT_PROCESO,             //proceso finalizado por exit
    OP_DESALOJO,                 //proceso desalojado (interrupción)
} op_dispatch;

//tipos de syscall
typedef enum {
    SYSCALL_MUTEX_CREATE = 100,
    SYSCALL_MUTEX_LOCK,
    SYSCALL_MUTEX_UNLOCK,
    SYSCALL_MEM_ALLOC,
    SYSCALL_MEM_FREE,
    SYSCALL_SLEEP,
    SYSCALL_STDOUT,
    SYSCALL_STDIN,
    SYSCALL_INIT_PROC,
} tipo_syscall;


//codigos de operacion entre km y cpu
typedef enum {
    OP_FETCH_INSTRUCCION = 20,  
    OP_INSTRUCCION_OK,           
    OP_CONTEXT_REQUEST,          
    OP_CONTEXT_RESPONSE,         
    OP_CONTEXT_UPDATE,           
    OP_CONTEXT_UPDATE_OK,        
    OP_MEMORY_READ,              // CPU solicita lectura de memoria (mock)
    OP_MEMORY_READ_OK,           // KM responde con valor leído (mock)
    OP_MEMORY_WRITE,             // CPU solicita escritura en memoria (mock)
    OP_MEMORY_WRITE_OK,          // KM confirma escritura (mock)
} op_kernel_memory;

//codigos de operacion de interrupciones (scheduler -> cpu)
typedef enum {
    OP_INTERRUPT_FIN_QUANTUM = 60,
} op_interrupt;

//handshake: identificacion de cliente al conectar con el scheduler
typedef enum {
    HSK_CPU = 0,
    HSK_IO
} handshake_cliente;


#endif