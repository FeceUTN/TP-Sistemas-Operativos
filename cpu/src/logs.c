#include "headers/logs.h"



void log_fetch(t_log* logger, uint32_t pid, uint32_t pc) {
    log_info(logger, "## PID: %u - FETCH - Program Counter: %u", pid, pc);
}

void log_instruccion_ejecutada(t_log* logger, uint32_t pid, const char* instruccion_raw) {
    log_info(logger, "## PID: %u - Ejecutando: %s", pid, instruccion_raw);
}

void log_interrupcion_recibida(t_log* logger) {
    log_info(logger, "## Interrupción recibida");
}

void log_lectura_memoria(t_log* logger, uint32_t pid, uint32_t direccion, uint32_t valor) {
    log_info(logger, "PID: %u - Acción: LEER - Dirección Física: %u - Valor: %u",
             pid, direccion, valor);
}

void log_escritura_memoria(t_log* logger, uint32_t pid, uint32_t direccion, uint32_t valor) {
    log_info(logger, "PID: %u - Acción: ESCRIBIR - Dirección Física: %u - Valor: %u",
             pid, direccion, valor);
}
