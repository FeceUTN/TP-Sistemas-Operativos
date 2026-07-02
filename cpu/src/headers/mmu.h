#ifndef CPU_MMU_H_
#define CPU_MMU_H_

#include "structs.h"
#include <commons/log.h>

bool mmu_traducir_direccion(cpu_state_t* cpu, uint32_t dir_logica, uint32_t tamanio,
                             uint32_t* dir_fisica, t_log* logger);

#endif
