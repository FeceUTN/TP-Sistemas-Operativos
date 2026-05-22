#ifndef CPU_CPU_H_
#define CPU_CPU_H_

#include "structs.h"
#include <commons/log.h>
#include <commons/config.h>


int cpu_inicializar(cpu_state_t* cpu, t_config* config, t_log* logger, const char* cpu_id);


void cpu_loop_principal(cpu_state_t* cpu, t_log* logger);


int cpu_pedir_contexto(cpu_state_t* cpu, uint32_t pid, t_log* logger);


int cpu_guardar_contexto(cpu_state_t* cpu, t_log* logger);


void cpu_destruir(cpu_state_t* cpu);

#endif
