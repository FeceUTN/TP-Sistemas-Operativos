#ifndef CONEXIONES_H_
#define CONEXIONES_H_

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/headers/conexiones.h>

extern t_log* logger;
extern t_config* config;

int conectar_kernel_memory();
int conectar_kernel_scheduler();
int conectar_memory_stick();

#endif
