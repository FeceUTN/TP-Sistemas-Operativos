#ifndef MAIN_H_
#define MAIN_H_

#include<stdlib.h>
#include<commons/log.h>
#include<commons/config.h>
#include<headers/conexion.h>

t_log* logger;
t_config* config;

void inicializar_recursos_ms(char* ruta_config);

#endif