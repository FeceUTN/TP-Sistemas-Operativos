#ifndef MAIN_H_
#define MAIN_H_

#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "commons/log.h"
#include "commons/config.h"
#include <headers/conexiones.h>

t_log* logger;
t_config* config;
long puerto_kmemory;
char* ip_kmemory;

void inicializarRecursosSwap(char* ruta_config);

#endif