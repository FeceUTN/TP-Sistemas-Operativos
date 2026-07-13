#ifndef COORDINACION_H_
#define COORDINACION_H_

#include <stdint.h>

void notificar_stick_KScheduler(uint32_t tamanio_stick);
int solicitar_compactacion_KScheduler(void);
int notificar_fin_compactacion_KScheduler(void);
void notificar_memoria_corrupta(void);

#endif