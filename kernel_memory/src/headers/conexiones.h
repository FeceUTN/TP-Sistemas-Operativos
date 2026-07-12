#ifndef CONEXIONES_H_
#define CONEXIONES_H_

#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "pthread.h"
#include "commons/log.h"
#include "commons/config.h"
#include <headers/memoria.h>
#include <headers/main.h>
#include <headers/operaciones.h>
#include <utils/headers/conexiones.h>
#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>

extern t_log* logger;
extern t_config* config;
extern int fd_KScheduler;

int crearServer();
int conectarCliente(int server_fd);
void manejoServer(int server_fd);
void* atender_cliente_nuevo(void* arg);
int manejoKScheduler(int cliente_fd);
int manejoMStick(int cliente_fd, uint32_t tamanio_stick);
int manejoCPU(int cliente_fd, uint32_t cpu_id);
int manejoSwap(int cliente_fd);
void notificar_stick_KScheduler(uint32_t tamanio_stick);
int solicitar_compactacion_KScheduler(void);
void notificar_fin_compactacion_KScheduler(void);
void notificar_memoria_corrupta(void);

#endif