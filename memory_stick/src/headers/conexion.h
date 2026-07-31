#ifndef CONEXION_H
#define CONEXION_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdint.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/headers/conexiones.h>
#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>

extern t_log* logger;
extern t_config* config;
extern void* memoria_principal;
extern uint32_t tamanio_memoria;
extern long memory_delay_ms;
extern char* identificador_ms;

int   conectar_kernel_memory(uint32_t tamanio);
int   crear_server();
void  loop_servidor(int server_fd);
void* atender_cpu(void* arg);
void* atender_kernel_memory(void* arg);
void  finalizar_por_desconexion_kmem(void);

#endif