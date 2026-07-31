#ifndef MAIN_H_
#define MAIN_H_

#include<stdlib.h>
#include<stdbool.h>
#include<commons/config.h>
#include<commons/log.h>
#include<headers/conexion.h>
#include<headers/planificacion.h>
#include<commons/collections/queue.h>
#include<pthread.h>
#include<semaphore.h>

int server_fd;
int socket_cliente;
int socket_conexion;
long puerto_escucha;
long puerto_kmem;
char* ip_kmem;
char* algoritmo_planificacion;
char** algoritmos_colas;
int quantum_rr;
char* desalojo_colas;
int tiempo_suspension;
int pid_counter;
int nivel_cmn;
bool usa_cmn;
int respuesta_espacio_global;
int respuesta_alloc;
int respuesta_init_proc;

t_log* logger;
t_config* config;

t_queue* cola_new;
t_queue* cola_ready;
t_queue** colas_multinivel;
t_list* lista_cpus;
t_list* lista_ios;
t_list* lista_blocked;
t_list* lista_recursos;
t_list* lista_susp_block;
t_list* lista_susp_ready;
t_list* lista_procesos_global;
t_list* lista_espera_memoria;

pthread_mutex_t mutex_lista_blocked;
pthread_mutex_t mutex_lista_susp_block;
pthread_mutex_t mutex_lista_susp_ready;
pthread_mutex_t mutex_cola_ready;
pthread_mutex_t mutex_cola_new;
pthread_mutex_t mutex_pid_counter;
pthread_mutex_t mutex_lista_cpus;
pthread_mutex_t mutex_lista_procesos_global;
pthread_mutex_t mutex_lista_espera_memoria;
pthread_mutex_t mutex_lista_ios;
pthread_mutex_t mutex_lista_recursos;
pthread_mutex_t mutex_mem_alloc_km;
pthread_mutex_t mutex_init_proc_km;
pthread_mutex_t mutex_espacio_km;
pthread_mutex_t mutex_gate_planificacion;
pthread_cond_t  cond_gate_planificacion;
bool planificacion_pausada;

sem_t sem_eventos_memoria;
sem_t sem_procesos_en_ready;
sem_t sem_respuesta_espacio;
sem_t sem_respuesta_alloc;
sem_t sem_procesos_en_new;
sem_t cpus_libres;
sem_t sem_desalojo_cpus;
sem_t sem_fin_compactacion;
sem_t sem_respuesta_init_proc;

void inicializar_recursos(char* ruta_config);
void crear_primer_proceso(char* ruta);
void inicializar_semaforos();

void liberar_recursos_scheduler(void);
void manejar_cierre(int senial);
void liberar_io_estructura(void* value);
void liberar_recurso_estructura(void* value);
void liberar_cpu_estructura(void* value);
void liberar_pcb_estructura(void* value);
void liberar_recursos_scheduler(void);
#endif
