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

int conectar_dispatch(t_config* config, t_log* logger, int cpu_id);
int conectar_interrupt(t_config* config, t_log* logger, int cpu_id);
int conectar_kernel_memory(t_config* config, t_log* logger, int cpu_id);


#endif
