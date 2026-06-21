#ifndef CONEXIONES_H_
#define CONEXIONES_H_

#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "stdint.h"
#include "commons/log.h"
#include "commons/config.h"
#include <utils/headers/conexiones.h>
#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>

extern t_log* logger;
extern t_config* config;
extern uint32_t block_size;
extern FILE* swap_file;

int iniciar_conexion_kmem(char* ip, long puerto);
void loop_swap(int fd_kmemory);

#endif