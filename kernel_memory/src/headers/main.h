#ifndef MAIN_H_
#define MAIN_H_

#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "pthread.h"
#include "commons/log.h"
#include "commons/config.h"

extern t_log* logger;
extern t_config* config;
extern long puerto_escucha;
extern t_dictionary* tabla_procesos;

extern pthread_mutex_t mutex_tabla_procesos;
extern pthread_mutex_t mutex_lista_sticks;
extern pthread_mutex_t mutex_swap_info;
extern pthread_mutex_t mutex_compactacion;

void inicializarRecursosKMemory(char* ruta_config);
void finalizar_por_bsod(void);

#endif