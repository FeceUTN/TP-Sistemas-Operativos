#ifndef CPU_REGISTROS_H_
#define CPU_REGISTROS_H_

#include "structs.h"
#include <stdbool.h>


void registros_inicializar(cpu_registros_t* regs);


uint32_t registro_obtener_valor(cpu_registros_t* regs, const char* nombre, bool* ok);


bool registro_set_valor(cpu_registros_t* regs, const char* nombre, uint32_t valor);


bool registro_es_8bits(const char* nombre);

#endif
