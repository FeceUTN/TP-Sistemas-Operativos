#ifndef MAIN_H_
#define MAIN_H_

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <headers/conexion.h>

t_log* logger;
t_config* config;

char* identificador_ms;
void* memoria_principal;
uint32_t tamanio_memoria;
long memory_delay_ms;

void inicializar_recursos_ms(const char* ruta_config);

#endif