#ifndef PLANIFICACION_H_
#define PLANIFICACION_H_

#include<commons/collections/queue.h>
#include"utils/headers/serializacion.h"
#include"utils/headers/cod_ops.h"
#include"utils/headers/estructuras.h"
#include<pthread.h>
#include<semaphore.h>
#include"headers/conexion.h"

extern int pid_counter;
extern t_queue* cola_new;
extern t_queue* cola_ready;
extern int socket_conexion;  // a kmem.
extern t_list* lista_cpus;
extern t_config* config;
extern int quantum_rr;
extern t_queue** colas_multinivel;
extern int nivel_cmn;
extern t_log* logger;
extern char* desalojo_colas;
extern t_list* lista_blocked;
extern t_list* lista_susp_block;
extern t_list* lista_susp_ready;
extern int tiempo_suspension;
extern t_list* lista_procesos_global;

//variables de comunicación
extern bool compactacion_en_curso;
extern int respuesta_espacio_global;
extern int respuesta_alloc;
extern int respuesta_init_proc;

extern pthread_mutex_t mutex_lista_blocked;
extern pthread_mutex_t mutex_lista_susp_block;
extern pthread_mutex_t mutex_lista_susp_ready;
extern pthread_mutex_t mutex_cola_ready;
extern pthread_mutex_t mutex_cola_new;
extern pthread_mutex_t mutex_pid_counter;
extern pthread_mutex_t mutex_lista_cpus;
extern pthread_mutex_t mutex_planificacion_frenada;
extern pthread_mutex_t mutex_lista_procesos_global;
extern pthread_mutex_t mutex_lista_ios;
extern pthread_mutex_t mutex_lista_recursos;
extern pthread_mutex_t mutex_mem_alloc_km;
extern pthread_mutex_t mutex_init_proc_km;


extern sem_t sem_eventos_memoria;
extern sem_t sem_procesos_en_ready;
extern sem_t sem_respuesta_espacio;
extern sem_t sem_respuesta_alloc;
extern sem_t sem_procesos_en_new;
extern sem_t cpus_libres;
extern sem_t sem_respuesta_init_proc;


void gestionar_creacion_proceso(char* path_proceso, int prioridad);
void* planificador_largo();
void* planificador_corto();
void* controlar_suspension(void* arg);
void evaluar_des_suspension();
void* planificador_mediano();
void fifo();
void rr();
void cmn();
t_cpu* elegir_cpu_libre();
void mandar_proc_a_cpu(t_pcb* pcb, t_cpu* cpu);
void* correr_quantum(void* arg);
bool intentar_desalojo_por_prioridad(t_pcb* pcb_entrante);
t_pcb* obtener_proc_mayor_prioridad(int* nivel_out);
bool ordenar_por_prioridad_y_tiempo(void* a, void* b);
void iniciar_desalojo_por_compactacion(t_cpu* cpu_solicitante);
void finalizar_operacion_io_y_ready(uint32_t pid);

#endif