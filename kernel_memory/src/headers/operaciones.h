#ifndef OPERACIONES_H_
#define OPERACIONES_H_

#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include "commons/log.h"
#include "commons/config.h"
#include <headers/main.h>
#include "headers/memoria.h"
#include "utils/headers/serializacion.h"

extern t_log* logger;
extern t_config* config;

int cargarInstrucciones(t_proceso* proc);
char* obtenerInstruccion(t_proceso* proc);
int lectura(uint32_t direccion_logica, size_t size, void* buffer_destino);
int escritura(uint32_t direccion_logica, size_t size, void* buffer_origen);
void enviar_instrucciones_proceso(int cliente_fd, t_proceso* proceso, int cod_op);

#endif