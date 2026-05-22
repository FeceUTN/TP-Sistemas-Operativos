#ifndef CPU_INTERRUPCIONES_H_
#define CPU_INTERRUPCIONES_H_

#include "structs.h"
#include <commons/log.h>
    
typedef struct {
    cpu_state_t* cpu;
    t_log* logger;
} interrupt_thread_args_t;


void* hilo_interrupciones(void* args);


bool hay_interrupcion_pendiente(cpu_state_t* cpu, uint32_t pid_actual);


void interrupts_inicializar(cpu_state_t* cpu);


void interrupts_destruir(cpu_state_t* cpu);

#endif
