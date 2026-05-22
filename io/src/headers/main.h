#ifndef MAIN_H_
#define MAIN_H_

#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "commons/log.h"
#include "commons/config.h"
#include "unistd.h"

t_log* logger;
t_config* config;
long puerto_scheduler;

typedef enum{IO_STDIN, IO_STDOUT, IO_SLEEP}io_type_t;

void inicializarRecursosIO(char* ruta_config, char* tipo_io);
#endif