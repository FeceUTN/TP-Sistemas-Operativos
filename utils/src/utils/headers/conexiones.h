#ifndef UTILS_CONEXIONES_H
#define UTILS_CONEXIONES_H

#include<commons/log.h>
#include<commons/config.h>
#include<commons/string.h>
#include<commons/txt.h>
#include<stdio.h>
#include<stdlib.h>
#include<signal.h>
#include<unistd.h>
#include<sys/socket.h>
#include<sys/types.h>
#include<netdb.h>
#include <string.h>


typedef enum{
    OPKM_INIT_PROC
}t_codigoop_kmem;

typedef enum{
    OPCPU_SEND_PROC
}t_codigoop_cpu;

typedef enum{
    ACEPTADO,
    DENEGADO
}t_cod_respuesta;


int iniciar_servidor(long puerto);
int crear_conexion(char* ip, long puerto);
int esperar_cliente(int socket_servidor);

#endif