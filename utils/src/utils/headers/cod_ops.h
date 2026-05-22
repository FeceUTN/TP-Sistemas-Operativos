#ifndef COD_OPS_H_
#define COD_OPS_H_

typedef enum{
    CPU,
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
typedef enum { //REVISAR: Hay que cambiar los valores según lo que pongamos
    OP_IO_SLEEP= 10, //Kernel ->IO SLEEP:[pid:u32][tiempo_ms:u32]
    OP_IO_STDIN= 11, //Kernel ->IO STDIN:[pid:u32][size:u32]
    OP_IO_STDOUT= 12, //Kernel -> IO STDOUT:[pid:u32][size:u32][data:size]
    OP_IO_FIN= 13, //IO -> Kernel (SLEEP/STDOUT):[pid:u32]
    OP_IO_FIN_STDIN= 14, //IO -> Kernel (STDIN):[pid:u32][size:u32][data:size]
} op_io_t;

typedef enum {
    HSK_CPU = 0,
    HSK_IO
} t_codops_cliente;

typedef enum{
    OPKM_INIT_PROC,
    OPKM_MEM_LIBRE
}t_codigoop_kmem;

typedef enum{
    OPCPU_SEND_PROC,
    OPCPU_READ,
    OPCPU_WRITE,
    OPCPU_INSTRUCCION,
    OPCPU_INSTRUCCIONES
}t_codigoop_cpu;

typedef enum{
    ACEPTADO,
    DENEGADO
}t_cod_respuesta;

#endif