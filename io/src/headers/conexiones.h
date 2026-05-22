#ifndef CONEXIONES_H_
#define CONEXIONES_H_

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/headers/conexiones.h>

// Variables globales definidas en main.h
extern t_log* logger;
extern t_config* config;

int conectar_scheduler(const char* tipo_str_io);

#endif