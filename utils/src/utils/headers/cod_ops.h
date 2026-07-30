#ifndef COD_OPS_H_
#define COD_OPS_H_

typedef enum{
    CPU = 0,
    KSCHEDULER,
    MSTICK,
    SWAP,
    IO_STDIN_MOD,
    IO_STDOUT_MOD,
    IO_SLEEP_MOD
} modulo;

/*Operaciones entre Kernel Scheduler e IO:
El Kernel envía una de estas operaciones al módulo IO que corresponda
IO responde con OP_IO_FIN (o OP_IO_FIN_STDIN para STDIN)*/
/* [FIX] Este es el enum CANONICO para Kernel Scheduler <-> IO.
 * El enum t_codigo_io (OPIO_EXECUTE_PROC / OPIO_FIN_PROC) queda DEPRECADO:
 * el modulo IO nunca lo implemento. No usarlo en codigo nuevo. */
typedef enum {
    OP_IO_SLEEP= 10, //Kernel ->IO SLEEP:[pid:u32][tiempo_ms:u32]
    OP_IO_STDIN= 11, //Kernel ->IO STDIN:[pid:u32][size:u32]
    OP_IO_STDOUT= 12, //Kernel -> IO STDOUT:[pid:u32][size:u32][data:size]
    OP_IO_FIN= 13, //IO -> Kernel (SLEEP/STDOUT):[pid:u32]
    OP_IO_FIN_STDIN= 14, //IO -> Kernel (STDIN):[pid:u32][size:u32][data:size]
    OP_IO_FIN_STDOUT,
    OP_IO_STDOUT_WRITE
} op_io_t;

//codigos de operacion entre km y cpu
typedef enum {
    OP_FETCH_INSTRUCCION = 20,  
    OP_INSTRUCCION_OK,           
    OP_CONTEXT_REQUEST,          
    OP_CONTEXT_RESPONSE,         
    OP_CONTEXT_UPDATE,           
    OP_CONTEXT_UPDATE_OK,        
    OP_MEMORY_READ,              // CPU solicita lectura de memoria (dirección FISICA, ya traducida por la MMU de la CPU)
    OP_MEMORY_READ_OK,           // KM responde con los bytes leídos
    OP_MEMORY_WRITE,             // CPU solicita escritura en memoria (dirección FISICA, ya traducida por la MMU de la CPU)
    OP_MEMORY_WRITE_OK,          // KM confirma escritura
    OP_GET_SEGMENT_SIZE,         // CPU -> KM: pide el SEGMENT_MAX_SIZE configurado (una vez, al conectar)
    OP_SEGMENT_SIZE_RESPONSE    // KM -> CPU: responde con el SEGMENT_MAX_SIZE (uint32_t)
} op_kernel_memory;

typedef enum {
    OP_DISPATCH_PROCESO = 35,    //pid a ejecutar
    OP_SYSCALL,                  //syscall realizada por el proceso
    OP_EXIT_PROCESO,             //proceso finalizado por exit
    OP_DESALOJO,                 //proceso desalojado 
} op_dispatch;

typedef enum {
    OP_INTERRUPT_FIN_QUANTUM = 40,
} op_interrupt;

//motivos de desalojo al scheduler
typedef enum {
    MOTIVO_SYSCALL = 45,
    MOTIVO_FIN_QUANTUM,
    MOTIVO_EXIT,
    MOTIVO_COMPACTACION,
    MOTIVO_SEG_FAULT,
} motivo_desalojo;

//tipos de syscall
typedef enum {
    SYSCALL_MUTEX_CREATE = 50,
    SYSCALL_MUTEX_LOCK,
    SYSCALL_MUTEX_UNLOCK,
    SYSCALL_MEM_ALLOC,
    SYSCALL_MEM_FREE,
    SYSCALL_SLEEP,
    SYSCALL_STDOUT,
    SYSCALL_STDIN,
    SYSCALL_INIT_PROC,
} tipo_syscall;

typedef enum {
    HSK_CPU = 60,
    HSK_IO,
    HSK_CPU_INTERRUPT
} t_codops_cliente;

typedef enum{
    OPKM_INIT_PROC = 65,
    OPKM_MEM_LIBRE,
    OPKM_MEM_CORRUPTA,
    OPKM_COMPACTAR,          //KMemory -> KScheduler: iniciar compactación (desalojar CPUs)
    OPKM_COMPACTAR_OK,       //KScheduler -> KMemory: CPUs desalojadas, puede compactar
    OPKM_FIN_COMPACTACION,   //KMemory -> KScheduler: compactación finalizada
    OPKM_SUSPEND_PROC,
    OPKM_CHECK_ESPACIO_LIBRE,
    OPKM_ESPACIO_DISPONIBLE,
    OPKM_NUEVO_STICK,
    OPKM_RESPUESTA_ESPACIO,
    OPKM_RESPUESTA_ALLOC,
    OPKM_RESPUESTA_INIT,
    OPKM_LECTURA_STDOUT,
    OPKM_RESPUESTA_LECTURA_STDOUT,
    OPKM_WRITE,
    OPKM_RESPUESTA_WRITE_OK,
    OPKM_CREAR_SEGMENTO,
    OPKM_FIN_PROC,
    OPKM_ELIMINAR_SEGMENTO
}t_codigoop_kmem;

typedef enum{
    OPCPU_SEND_PROC = 85,
    OPCPU_INTERRUPT_PROC,
    OPCPU_READ,
    OPCPU_WRITE,
    OPCPU_INSTRUCCION,
    OPCPU_INSTRUCCIONES,
}t_codigoop_cpu;

typedef enum{
    OPIO_EXECUTE_PROC=95,
    OPIO_FIN_PROC
}t_codigo_io;

typedef enum{
    ACEPTADO = 100,
    DENEGADO
}t_cod_respuesta;

typedef enum{
    OPSWAP_READ = 120,
    OPSWAP_WRITE
}op_swap;

#endif