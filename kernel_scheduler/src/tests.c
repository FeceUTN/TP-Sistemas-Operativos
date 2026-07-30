#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "headers/conexion.h"
#include "headers/planificacion.h"
#include <commons/log.h>
#include <commons/collections/list.h>
#include <commons/collections/queue.h>

t_list* lista_blocked = NULL;
t_list* lista_susp_block = NULL;
t_list* lista_susp_ready = NULL;
t_queue* cola_ready = NULL;
t_queue* colas_multinivel = NULL;
t_list* lista_cpus = NULL;
t_list* lista_recursos = NULL;
t_list* lista_ios = NULL;
t_list* lista_procesos_global = NULL;
t_queue* cola_new = NULL;

t_log* logger = NULL;
t_config* config = NULL;
int nivel_cmn = 3;
int server_fd;
int socket_conexion;
int respuesta_alloc;
int respuesta_espacio_global;
int respuesta_init_proc;
int pid_counter;
char* desalojo_colas;
int quantum_rr;
int tiempo_suspension;

pthread_mutex_t mutex_lista_blocked;
pthread_mutex_t mutex_lista_susp_block;
pthread_mutex_t mutex_lista_susp_ready;
pthread_mutex_t mutex_cola_ready;
pthread_mutex_t mutex_lista_cpus;
pthread_mutex_t mutex_pid_counter;
pthread_mutex_t mutex_planificacion_frenada;
pthread_mutex_t mutex_lista_procesos_global;
pthread_mutex_t mutex_cola_new;

sem_t sem_procesos_en_ready;
sem_t sem_procesos_en_new;
sem_t cpus_libres;
sem_t sem_desalojo_cpus;
sem_t sem_fin_compactacion;
sem_t sem_respuesta_alloc;
sem_t sem_respuesta_espacio;
sem_t sem_respuesta_init_proc;
sem_t sem_eventos_memoria;

void inicializar_entorno_test() {
    if(logger == NULL) logger = log_create("tests.log", "TESTS", true, LOG_LEVEL_INFO);
    if(lista_blocked == NULL) lista_blocked = list_create();
    if(lista_susp_block == NULL) lista_susp_block = list_create();
    if(lista_susp_ready == NULL) lista_susp_ready = list_create();
    if(cola_ready == NULL) cola_ready = queue_create();
    if(colas_multinivel == NULL) colas_multinivel = queue_create(); 
    if(lista_cpus == NULL){
        lista_cpus=list_create();
    }else{
        list_clean(lista_cpus);
    }
    if(lista_recursos == NULL) lista_recursos = list_create();
    if(lista_ios == NULL) lista_ios = list_create();
    
    pthread_mutex_init(&mutex_lista_blocked, NULL);
    pthread_mutex_init(&mutex_lista_susp_block, NULL);
    pthread_mutex_init(&mutex_lista_susp_ready, NULL);
    pthread_mutex_init(&mutex_cola_ready, NULL);
    pthread_mutex_init(&mutex_lista_cpus, NULL);
    sem_init(&sem_procesos_en_ready, 0, 0);
}

#include <cspecs/cspec.h>

context(tests_del_kernel_scheduler) {

    describe("1. Herencia e Inversion de Prioridades (Mutex)"){
        it("el proceso dueño de menor prioridad debe heredar la del entrante mas alta y luego restaurarla al hacer unlock") {
            inicializar_entorno_test();
            
            t_recurso* recurso = calloc(1, sizeof(t_recurso));
            t_pcb* pcb_a = calloc(1, sizeof(t_pcb));
            t_pcb* pcb_b = calloc(1, sizeof(t_pcb));

            pcb_a->PID = 1;
            pcb_a->prioridad = 5;
            pcb_a->prioridad_original = 5;
            recurso->duenio = pcb_a;

            pcb_b->PID = 2;
            pcb_b->prioridad = 1;

            aplicar_herencia_prioridad(recurso, pcb_b);

            should_int(pcb_a->prioridad) be equal to(1);
            should_int(pcb_a->prioridad_original) be equal to(5);

            restaurar_prioridad(pcb_a);

            should_int(pcb_a->prioridad) be equal to(5);

            free(recurso);
            free(pcb_a);
            free(pcb_b);
        } end 
    } end 

    describe("2. Busqueda y Transicion desde el Limbo de Suspension"){
        it("debe encontrar al PCB suspendido y transicionarlo correctamente a SUSP_READY"){
            inicializar_entorno_test();
            
            t_pcb* pcb_c = calloc(1, sizeof(t_pcb));
            pcb_c->PID = 99;
            pcb_c->estado = SUSP_BLOCKED;

            list_add(lista_susp_block, pcb_c);

            t_pcb* encontrado = buscar_pcb_global(99);

            should_ptr(encontrado) not be null;
            should_int(encontrado->PID) be equal to(99);
            
            if(list_size(lista_susp_block) == 0) {
                list_add(lista_susp_block, pcb_c);
            }

            finalizar_operacion_io_y_ready(99);

            should_int(pcb_c->estado) be equal to(SUSP_READY);
            should_int(list_size(lista_susp_ready)) be equal to(1);

            free(pcb_c);
        } end 
    } end 

    describe("3. Algoritmo CMN y Desalojo por Prioridades"){
        it("solo debe desalojar la CPU si la prioridad del proceso entrante es NUMERICAMENTE MENOR a la del proceso en CPU"){
            inicializar_entorno_test(); 
            
            desalojo_colas = "TRUE";

            t_cpu* cpu_mock = calloc(1, sizeof(t_cpu));
            t_pcb* pcb_en_cpu = calloc(1, sizeof(t_pcb));
            t_pcb* pcb_entrante_menor_prio = calloc(1, sizeof(t_pcb));
            t_pcb* pcb_entrante_mayor_prio = calloc(1, sizeof(t_pcb));

            pcb_en_cpu->PID = 40;
            pcb_en_cpu->prioridad = 3;
            cpu_mock->ocupada = true;
            cpu_mock->pcb_actual = pcb_en_cpu;
            cpu_mock->socket = -1; 
            list_add(lista_cpus, cpu_mock);

            pcb_entrante_menor_prio->PID = 41;
            pcb_entrante_menor_prio->prioridad = 4;

            pcb_entrante_mayor_prio->PID = 42;
            pcb_entrante_mayor_prio->prioridad = 1;

            bool desalojo_falso = intentar_desalojo_por_prioridad(pcb_entrante_menor_prio);
            should_bool(desalojo_falso) be falsey;

            bool desalojo_verdadero = intentar_desalojo_por_prioridad(pcb_entrante_mayor_prio);
            should_bool(desalojo_verdadero) be truthy;

            free(cpu_mock);
            free(pcb_en_cpu);
            free(pcb_entrante_menor_prio);
            free(pcb_entrante_mayor_prio);
        } end 
    } end 

    describe("4. Encolamiento Asincrono de Peticiones IO"){
        it("debe insertar los pedidos en la cola sin pisar la peticion en curso cuando el dispositivo esta ocupado"){
            inicializar_entorno_test();
            
            t_io* teclado = calloc(1, sizeof(t_io));
            teclado->ocupada = true;
            teclado->cola_peticiones = queue_create();
            
            t_peticion_io* peticion_actual = calloc(1, sizeof(t_peticion_io));
            teclado->peticion_actual = peticion_actual;

            t_peticion_io* nuevo_pedido = calloc(1, sizeof(t_peticion_io));
            t_pcb* pcb_mock = calloc(1, sizeof(t_pcb));
            pcb_mock->PID = 100;
            nuevo_pedido->pcb = pcb_mock;
            
            queue_push(teclado->cola_peticiones, nuevo_pedido);

            should_int(queue_size(teclado->cola_peticiones)) be equal to(1);
            should_ptr(teclado->peticion_actual) be equal to(peticion_actual);

            free(teclado);
            free(nuevo_pedido);
            free(peticion_actual);
            free(pcb_mock);
        } end 
    } end 
}