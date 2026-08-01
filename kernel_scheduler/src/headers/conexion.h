#ifndef CONEXION_H_
#define CONEXION_H_

#include <commons/log.h>
#include <commons/config.h>
#include <stdbool.h>
#include <semaphore.h>
#include <utils/headers/conexiones.h>
#include "headers/planificacion.h"
#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>
#include <utils/headers/estructuras.h>

/* Ticket de espera para una respuesta de Kernel Memory (ALLOC/FREE/INIT_PROC).
 * Kernel Memory procesa las peticiones de este scheduler en un unico hilo
 * worker FIFO, asi que el orden de llegada de las respuestas respeta el
 * orden de envio de las peticiones del mismo tipo. Encolando un ticket por
 * pedido evitamos que un solo mutex global bloquee a las demas CPUs
 * mientras se espera la respuesta de una de ellas (ej. una compactacion). */
typedef struct {
    sem_t sem;
    int resultado;
} t_espera_kmem;

extern t_config* config;
extern t_log* logger;
extern t_list* lista_ios;
extern t_list* lista_blocked;
extern t_queue* cola_ready;
extern t_queue** colas_multinivel;
extern t_list* lista_recursos;
extern int respuesta_espacio_global;
extern t_queue* cola_espera_alloc;
extern t_queue* cola_espera_init_proc;
extern t_list* lista_procesos_global;
extern int server_fd;
extern long puerto_escucha;
extern long puerto_kmem;
extern char* ip_kmem;

extern sem_t sem_desalojo_cpus;
extern sem_t sem_fin_compactacion;

extern pthread_mutex_t mutex_lista_procesos_global;
extern pthread_mutex_t mutex_lista_ios;
extern pthread_mutex_t mutex_lista_recursos;
extern pthread_mutex_t mutex_mem_alloc_km;
extern pthread_mutex_t mutex_init_proc_km;
extern pthread_mutex_t mutex_socket_kmem;

typedef enum{
    INT_NINGUNA = 0,
    INT_FIN_QUANTUM,
    INT_DESALOJO_PRIORIDAD,
    INT_COMPACTACION
}t_motivo_interrupcion;

int crear_server();
int conectar_cliente(int server_fd);
int iniciar_conexion_kmem(char* ip, long puerto);
void* atender_cliente(void* arg);
void manejar_conexion_cpu(int socket_cliente, int cpu_id);
void manejar_conexion_cpu_interrupt(int socket_cliente, int cpu_id);
void manejar_conexion_io(int socket_cliente, t_paquete* paquete);
void* escuchar_kernel_memory(void* arg);
void disparar_bsod();
t_recurso* buscar_recurso(char* nombre_recurso);
t_io* buscar_struct_io(char* nombre_io);
t_io* buscar_io_por_socket(int socket_buscado);
t_cpu* obtener_cpu(int socket_des);
void mandar_mensaje_liberar_memoria(uint32_t pid);
void aplicar_herencia_prioridad(t_recurso* recurso, t_pcb* pcb_bloqueado);
void restaurar_prioridad(t_pcb* pcb);
t_io* buscar_io_activa_por_pid(uint32_t pid);
void desencolar_siguiente_peticion(t_io* io_actual);
void solicitar_escritura_memoria(uint32_t pid, uint32_t dir_logica, int tamanio, void* datos);
void solicitar_lectura_memoria(uint32_t pid, uint32_t dir_logica, int tamanio, int op_code_lectura);
void enviar_pid_y_parametro(int socket_destino, int op_code, uint32_t pid, uint32_t parametro);
void solicitar_creacion_segmento(uint32_t pid, int id_segmento, int tamanio);
void solicitar_eliminacion_segmento(uint32_t pid, int id_segmento);
t_pcb* buscar_pcb_global(int pid);
bool remover_pcb_de_bloqueados(int pid);
void saltear_contexto_cpu(t_buffer* buffer, uint32_t* pid_out);
void enviar_interrupcion(t_cpu* cpu, t_motivo_interrupcion motivo);  
void liberar_cpu(t_cpu* cpu);
void marcar_espera_kmem(t_cpu* cpu, bool en_espera);                                         
void desconectar_cpu(t_cpu* cpu);                                      

#endif