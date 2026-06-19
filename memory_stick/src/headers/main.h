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

// Genera un config para cada memory stick a partir del config base (memStick.config), con puerto y delay propios.
// Retorna la ruta del config generado.
char* generar_config(const char* ruta_config_base, const char* identificador, long delay_ms);

void inicializar_recursos_ms(const char* ruta_config_propio, const char* identificador);

#endif