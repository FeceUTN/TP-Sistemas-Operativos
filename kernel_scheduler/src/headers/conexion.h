#ifndef CONEXION_H_
#define CONEXION_H_

#include<commons/log.h>
#include<commons/config.h>
#include<utils/headers/conexiones.h>
#include"headers/planificacion.h"
#include<utils/headers/serializacion.h>
#include<utils/headers/cod_ops.h>
#include<utils/headers/estructuras.h>
#include"commons/log.h"

extern t_config* config;
extern t_log* logger;
extern t_list* lista_ios;
extern t_list* lista_blocked;
extern t_queue* cola_ready;
extern t_queue** colas_multinivel;
extern t_list* lista_recursos;
extern int respuesta_espacio_global;
extern int respuesta_alloc;
extern t_list* lista_procesos_global;
extern int server_fd;

extern sem_t sem_desalojo_cpus;
extern sem_t sem_fin_compactacion;

extern pthread_mutex_t mutex_planificacion_frenada;
extern pthread_mutex_t mutex_lista_procesos_global;
extern pthread_mutex_t mutex_lista_ios;
extern pthread_mutex_t mutex_lista_recursos;
extern pthread_mutex_t mutex_mem_alloc_km;
extern pthread_mutex_t mutex_init_proc_km;

typedef enum{
    SYS_INIT_PROC
}t_codop_sys;

int crear_server();
int conectar_cliente(int server_fd);
int iniciar_conexion_kmem(char* ip, long puerto);
void* atender_cliente(void* arg);
void manejar_conexion_cpu(int socket_cliente, int cpu_id);
void manejar_conexion_cpu_interrupt(int socket_cliente, int cpu_id);
void manejar_conexion_io(int socket_cliente);
void* escuchar_kernel_memory(void* arg);
void disparar_bsod();
t_pcb* buscar_pcb_global(int pid);
t_recurso* buscar_recurso(char* nombre_recurso);
t_io* buscar_struct_io(char* nombre_io);
t_io* buscar_io_por_socket(int socket_buscado);
t_cpu* obtener_cpu(int socket_des);
int obtener_socket_io(char* nombre_io);
void mandar_mensaje_liberar_memoria(uint32_t pid);
void aplicar_herencia_prioridad(t_recurso* recurso, t_pcb* pcb_bloqueado); //creo que van en planificacion junto con la estructura de recurso, revisar
void restaurar_prioridad(t_pcb* pcb);
t_io* buscar_io_activa_por_pid(uint32_t pid);
void desencolar_siguiente_peticion(t_io* io_actual);
void solicitar_escritura_memoria(uint32_t pid, uint32_t dir_fisica, int tamanio, void* datos);
void solicitar_lectura_memoria(uint32_t pid, uint32_t dir_fisica, int tamanio, int op_code_lectura);
void enviar_pid_y_parametro(int socket_destino, int op_code, uint32_t pid, int parametro);
void solicitar_creacion_segmento(uint32_t pid, int id_segmento, int tamanio);

#endif