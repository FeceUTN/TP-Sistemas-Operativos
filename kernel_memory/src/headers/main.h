#ifndef MAIN_H_
#define MAIN_H_

#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "commons/log.h"
#include "commons/config.h"
#include <headers/conexiones.h>

extern t_log* logger;
extern t_config* config;
extern long puerto_escucha;
extern t_dictionary* tabla_procesos;

void inicializarRecursosKMemory(char* ruta_config);

#endif