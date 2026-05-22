#ifndef CPU_LOGS_H_
#define CPU_LOGS_H_

#include <commons/log.h>
#include <stdint.h>


void log_fetch(t_log* logger, uint32_t pid, uint32_t pc);

void log_instruccion_ejecutada(t_log* logger, uint32_t pid, const char* instruccion_raw);

void log_interrupcion_recibida(t_log* logger);

void log_lectura_memoria(t_log* logger, uint32_t pid, uint32_t direccion, uint32_t valor);

void log_escritura_memoria(t_log* logger, uint32_t pid, uint32_t direccion, uint32_t valor);

#endif
