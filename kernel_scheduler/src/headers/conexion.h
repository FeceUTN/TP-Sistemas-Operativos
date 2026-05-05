#ifndef CONEXION_H_
#define CONEXION_H_

#include<commons/log.h>
#include<commons/config.h>
#include<utils/headers/conexiones.h>

extern t_config* config;
extern t_log* logger;

int crear_server();
int conectar_cliente(int server_fd);
int iniciar_conexion_kmem(char* ip, long puerto);

#endif