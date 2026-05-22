#ifndef CONEXIONES_H_
#define CONEXIONES_H_

#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "pthread.h"
#include "commons/log.h"
#include "commons/config.h"
#include <headers/memoria.h>
#include <headers/operaciones.h>
#include <utils/headers/conexiones.h>
#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>

extern t_log* logger;
extern t_config* config;

int crearServer();
int conectarCliente(int server_fd);

#endif