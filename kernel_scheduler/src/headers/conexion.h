#ifndef CONEXION_H_
#define CONEXION_H_

#include<commons/log.h>
#include<commons/config.h>
#include<utils/headers/conexiones.h>
#include"headers/planificacion.h"
#include<utils/headers/serializacion.h>
#include<utils/headers/cod_ops.h>

extern config;
extern logger;
extern lista_ios;
extern lista_blocked;
extern cola_ready;
extern lista_recursos;

int crear_server();
int conectar_cliente(int server_fd);
int iniciar_conexion_kmem(char* ip, long puerto);
void* atender_cliente(void* arg);
void manejar_conexion_cpu(int socket_cliente);
void manejar_conexion_io(int socket_cliente);
t_cpu* obtener_cpu(int socket_des);
int obtener_socket_io(char* nombre_io);
t_pcb* buscar_pcb_global(int pid);
t_recurso* buscar_recurso(char* nombre_recurso);
void mandar_mensaje_liberar_memoria(uint32_t pid);
typedef enum{
    SYS_INIT_PROC
}t_codop_sys;
typedef struct{
    int socket;
    char* nombre;
}t_io;

typedef struct{
    char* nombre;
    int instancias;
    t_queue* cola_bloqueados;
    pthread_mutex_t mutex_recursos;
}t_recurso;

#endif