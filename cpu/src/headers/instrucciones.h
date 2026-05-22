#ifndef CPU_INSTRUCCIONES_H_
#define CPU_INSTRUCCIONES_H_

#include "structs.h"
#include <commons/log.h>

resultado_ejecucion ejecutar_instruccion(cpu_state_t* cpu, instruccion_t* inst, t_log* logger);

#endif
