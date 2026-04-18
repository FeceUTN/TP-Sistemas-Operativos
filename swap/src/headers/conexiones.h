#ifndef CONEXIONES_H_
#define CONEXIONES_H_

#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "commons/log.h"
#include "commons/config.h"
#include <utils/headers/conexiones.h>

extern t_log* logger;
extern t_config* config;

int iniciar_conexion_kmem(char* ip, long puerto);

#endif