#ifndef OPERACIONES_H_
#define OPERACIONES_H_

#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <pthread.h>
#include "commons/log.h"
#include "commons/config.h"
#include "headers/memoria.h"
#include "headers/coordinacion.h"
#include "utils/headers/serializacion.h"
#include <utils/headers/cod_ops.h>

extern t_log* logger;
extern t_config* config;

int cargarInstrucciones(t_proceso* proc);
char* obtenerInstruccion(t_proceso* proc, uint32_t pc);
int lectura(uint32_t pid, uint32_t direccion_logica, size_t size, void* buffer_destino);
int escritura(uint32_t pid, uint32_t direccion_logica, size_t size, void* buffer_origen);
int lectura_logica(uint32_t pid, uint32_t direccion_logica, size_t size, void* buffer_destino);
int escritura_logica(uint32_t pid, uint32_t direccion_logica, size_t size, void* buffer_origen);
uint32_t traducir_direccion_logica(t_proceso* proc, uint32_t dir_logica, uint32_t tamanio);

void enviar_instruccion_proceso(int cliente_fd, t_proceso* proceso, uint32_t pc);
void actualizar_contexto_proceso(t_proceso* proceso, void* datos_contexto);
void enviar_contexto_proceso(int cliente_fd, t_proceso* proceso);
int leer_de_sticks(uint32_t dir_fisica, size_t size, void* buffer_destino);
int escribir_en_sticks(uint32_t dir_fisica, size_t size, void* buffer_origen);

#endif