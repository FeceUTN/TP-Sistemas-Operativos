#ifndef MAIN_H_
#define MAIN_H_

#include<stdlib.h>
#include<commons/config.h>
#include<commons/log.h>
#include<headers/conexion.h>

int server_fd=-1;
int socket_cliente;
int socket_conexion;
t_config* config;
t_log* logger;
long puerto_escucha;
long puerto_kmem;
char* ip_kmem;
char* algoritmo_planificacion;

t_log* logger;
t_config* config;

void inicializar_recursos(char* ruta_config);

#endif