#ifndef CONEXION_H
#define CONEXION_H

#include<commons/log.h>
#include<commons/config.h>
#include<utils/headers/conexiones.h>

int conectar_kernel_memory();
int crear_server();
int conectar_cliente(int server_fd);

#endif