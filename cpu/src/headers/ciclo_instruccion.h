#ifndef CPU_CICLO_INSTRUCCION_H_
#define CPU_CICLO_INSTRUCCION_H_

#include "structs.h"
#include <commons/log.h>


void ciclo_instruccion(cpu_state_t* cpu, t_log* logger);

//solicita instruccion al kernel memory
char* fetch(cpu_state_t* cpu, t_log* logger);


void cpu_guardar_contexto_interno(cpu_state_t* cpu, t_log* logger);

#endif
