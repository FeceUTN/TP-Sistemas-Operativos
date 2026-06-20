#ifndef MAIN_H_
#define MAIN_H_

#include<stdlib.h>
#include<commons/config.h>
#include<commons/log.h>
#include<headers/conexion.h>
#include<headers/planificacion.h>
#include<commons/collections/queue.h>
#include<pthread.h>

int server_fd;
int socket_cliente;
int socket_conexion;
t_config* config;
t_log* logger;
long puerto_escucha;
long puerto_kmem;
char* ip_kmem;
char* algoritmo_planificacion;
char* algoritmo_planificacion;
char** algoritmos_colas; 
int quantum_rr;
char* desalojo_colas;
int tiempo_suspension;
int pid_counter;
int nivel_cmn;

t_log* logger;
t_config* config;

t_queue* cola_new;
t_queue* cola_ready;
t_queue* colas_multinivel;
t_list* lista_cpus;
t_list* lista_ios;
t_list* lista_blocked;
t_list* lista_recursos;

void inicializar_recursos(char* ruta_config);
void crear_primer_proceso(char* ruta);

#endif