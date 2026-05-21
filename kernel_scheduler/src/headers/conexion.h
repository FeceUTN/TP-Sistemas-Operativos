#ifndef CONEXION_H_
#define CONEXION_H_

#include<commons/log.h>
#include<commons/config.h>
#include<utils/headers/conexiones.h>
#include"headers/planificacion.h"
#include<utils/headers/serializacion.h>

extern t_config* config;
extern t_log* logger;

int crear_server();
int conectar_cliente(int server_fd);
int iniciar_conexion_kmem(char* ip, long puerto);
void* atender_cliente(void* arg);
void manejar_conexion_cpu(int socket_cliente);
void manejar_conexion_io(int socket_cliente);

typedef enum{
    SYS_INIT_PROC
}t_codop_sys;

typedef enum{
    HSK_CPU,
    HSK_IO
}t_codops_cliente;

#endif