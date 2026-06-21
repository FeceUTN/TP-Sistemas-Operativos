#ifndef MAIN_H_
#define MAIN_H_

#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "stdint.h"
#include "commons/log.h"
#include "commons/config.h"
#include <headers/conexiones.h>

t_log* logger;
t_config* config;
long puerto_kmemory;
char* ip_kmemory;
char* swap_file_path;
uint32_t swap_file_size;
uint32_t block_size;
FILE* swap_file;

void inicializarRecursosSwap(char* ruta_config);

#endif