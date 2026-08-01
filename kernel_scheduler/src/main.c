#include"headers/main.h"
#include<signal.h>
#include<unistd.h>
#include<commons/string.h>

void manejar_cierre(int senial) {
    (void) senial;

    if (logger) log_info(logger, "Señal de interrupción recibida. Cerrando Kernel Scheduler de forma segura...");

    liberar_recursos_scheduler();

    if (logger) log_destroy(logger);
    if (config) config_destroy(config);

    exit(EXIT_SUCCESS);
}

int main(int argc, char* argv[]) {
    signal(SIGINT, manejar_cierre);
    signal(SIGTERM, manejar_cierre);

    if(argc<3){
        printf("Error al iniciar Kernel Scheduler, falta de argumentos");
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];
    char* ruta_proceso=argv[2];

    inicializar_recursos(ruta_config);
    inicializar_semaforos();

    server_fd = crear_server();

    int puerto = config_get_int_value(config,"PUERTO_KMEMORY");
    socket_conexion = iniciar_conexion_kmem(ip_kmem,puerto);

    pthread_t hilo_planilargo, hilo_planimediano, hilo_planicorto,hilo_escucha_memoria;
    pthread_create(&hilo_planilargo,NULL,planificador_largo,NULL);
    pthread_detach(hilo_planilargo);
    pthread_create(&hilo_planimediano, NULL, planificador_mediano, NULL);
    pthread_detach(hilo_planimediano);
    pthread_create(&hilo_planicorto,NULL,planificador_corto,NULL);
    pthread_detach(hilo_planicorto);
    pthread_create(&hilo_escucha_memoria,NULL,escuchar_kernel_memory,&socket_conexion);
    pthread_t hilo_proceso_inicial;
    pthread_create(&hilo_proceso_inicial, NULL, (void* (*)(void*))crear_primer_proceso, (void*) ruta_proceso);
    pthread_detach(hilo_proceso_inicial);

    while(1){
        int* socket_cliente_puntero = malloc(sizeof(int));
        *socket_cliente_puntero= esperar_cliente(server_fd);
        if(*socket_cliente_puntero>0){
            pthread_t hilo_cliente;
            pthread_create(&hilo_cliente, NULL,atender_cliente,socket_cliente_puntero);
            pthread_detach(hilo_cliente);
        }else{
            free(socket_cliente_puntero);
        }
    }
    
    return 0;
}

void inicializar_recursos(char* ruta_config){
    config= config_create(ruta_config);
    char* config_log_level_str = config_get_string_value(config, "LOG_LEVEL");
    if(config_log_level_str != NULL){
        t_log_level nivel = log_level_from_string(config_log_level_str);
        logger = log_create("kschedule.log", "KSchedule", true, nivel);
    }else{
        logger = log_create("kschedule.log", "KSchedule", true, LOG_LEVEL_INFO);
    }
    algoritmo_planificacion= config_get_string_value(config,"PLANIFICATION_ALGORITHM");
    puerto_escucha=config_get_long_value(config,"PUERTO_ESCUCHA");
    puerto_kmem=config_get_long_value(config,"PUERTO_KMEMORY");
    ip_kmem=config_get_string_value(config,"IP_KMEMORY");
    usa_cmn = (algoritmo_planificacion != NULL && strcmp(algoritmo_planificacion, "CMN") == 0);
    nivel_cmn = 0;
    algoritmos_colas = NULL;
    colas_multinivel = NULL;

    if(usa_cmn){
        if(!config_has_property(config, "QUEUES_ALGORITHMS")){
            log_error(logger, "PLANIFICATION_ALGORITHM=CMN pero falta QUEUES_ALGORITHMS en el config");
            exit(EXIT_FAILURE);
        }
        algoritmos_colas = config_get_array_value(config, "QUEUES_ALGORITHMS");
        while(algoritmos_colas[nivel_cmn] != NULL){
            nivel_cmn++;
        }
        if(nivel_cmn == 0){
            log_error(logger, "QUEUES_ALGORITHMS vacio");
            exit(EXIT_FAILURE);
        }
        colas_multinivel = malloc(sizeof(t_queue*) * nivel_cmn);
        for(int i = 0; i < nivel_cmn; i++){
            colas_multinivel[i] = queue_create();
        }
        log_info(logger, "CMN habilitado con %d niveles de prioridad (0..%d)", nivel_cmn, nivel_cmn-1);
    }

    quantum_rr = config_get_int_value(config, "RR_QUANTUM");
    desalojo_colas = config_get_string_value(config, "QUEUE_PREEMPTION");
    tiempo_suspension = config_get_int_value(config, "SUSPENSION_TIMEOUT");

    cola_new = queue_create();
    cola_ready = queue_create();
    lista_cpus = list_create();
    lista_ios = list_create();
    lista_blocked = list_create();
    lista_recursos = list_create();
    lista_susp_block = list_create();
    lista_susp_ready = list_create();
    lista_procesos_global = list_create();
    lista_espera_memoria = list_create();

    pid_counter = 0;

    log_info(logger, "Recursos del Scheduler inicializados. Algoritmo principal: %s", algoritmo_planificacion);
}

void crear_primer_proceso(char* ruta){
    t_pcb* pcb = malloc(sizeof(t_pcb));
    pcb->estado=NEW;
    pcb->path=string_duplicate(ruta);
    pcb->PID=0;
    pcb->prioridad=0;
    pcb->prioridad_original=0;
    pcb->momento_suspension=0;
    pcb->mutex_esperado=NULL;
    pcb->block_seq=0;
    pcb->alloc_pendiente=false;
    pcb->alloc_seg_id=0;
    pcb->alloc_tam=0;
    pcb->mem_op_pendiente=false;
    pcb->mem_op_sentido=MEM_OP_LECTURA;
    pcb->mem_op_direccion=0;
    pcb->mem_op_tamanio=0;
    pcb->mem_op_buffer=NULL;
    pcb->mem_op_socket_io=-1;
    pcb->block_seq_op_mem=0;

    pthread_mutex_lock(&mutex_lista_procesos_global);
    list_add(lista_procesos_global,pcb);
    pthread_mutex_unlock(&mutex_lista_procesos_global);

    log_info(logger, "## (%d) Se crea el proceso - Estado: NEW", pcb->PID);
    
    t_espera_kmem espera = { .resultado = 0 };
    sem_init(&espera.sem, 0, 0);

    pthread_mutex_lock(&mutex_init_proc_km);
    t_buffer* buffer = crear_buffer(sizeof(uint32_t) + sizeof(uint32_t) + strlen(ruta) + 1);
    uint32_t pid_cero = 0;
    uint32_t length_path = strlen(ruta) + 1;
    agregar_a_buffer(buffer, &pid_cero, sizeof(uint32_t));
    agregar_a_buffer(buffer, &length_path, sizeof(uint32_t));
    agregar_a_buffer(buffer, pcb->path, length_path);
    queue_push(cola_espera_init_proc, &espera);
    empaquetar(buffer, socket_conexion, OPKM_INIT_PROC);
    pthread_mutex_unlock(&mutex_init_proc_km);

    sem_wait(&espera.sem);
    int resultado = espera.resultado;
    sem_destroy(&espera.sem);

    if(resultado != 1){
        log_error(logger, "Kernel Memory rechazo la inicializacion del proceso inicial (PID 0)");
        log_pasaje_a_exit(pcb);
        pcb->estado = EXIT;
        pthread_mutex_lock(&mutex_lista_procesos_global);
        list_remove_element(lista_procesos_global, pcb);
        pthread_mutex_unlock(&mutex_lista_procesos_global);
        liberar_pcb(pcb);
        return;
    }

    pthread_mutex_lock(&mutex_cola_new);
    queue_push(cola_new, pcb);
    pthread_mutex_unlock(&mutex_cola_new);

    sem_post(&sem_procesos_en_new);
}

void inicializar_semaforos(){
    pthread_mutex_init(&mutex_lista_blocked, NULL);
    pthread_mutex_init(&mutex_lista_susp_block, NULL);
    pthread_mutex_init(&mutex_lista_susp_ready, NULL);
    pthread_mutex_init(&mutex_cola_ready, NULL);
    pthread_mutex_init(&mutex_cola_new, NULL);
    pthread_mutex_init(&mutex_pid_counter, NULL);
    pthread_mutex_init(&mutex_lista_cpus, NULL);
    pthread_mutex_init(&mutex_lista_procesos_global,NULL);
    pthread_mutex_init(&mutex_lista_espera_memoria, NULL);
    pthread_mutex_init(&mutex_lista_ios, NULL);
    pthread_mutex_init(&mutex_lista_recursos, NULL);
    pthread_mutex_init(&mutex_mem_alloc_km, NULL);
    pthread_mutex_init(&mutex_init_proc_km, NULL);
    pthread_mutex_init(&mutex_espacio_km, NULL);

    pthread_mutex_init(&mutex_gate_planificacion, NULL);
    pthread_cond_init(&cond_gate_planificacion, NULL);
    planificacion_pausada = false;

    sem_init(&sem_eventos_memoria, 0, 0);
    sem_init(&sem_procesos_en_ready, 0, 0);
    sem_init(&sem_respuesta_espacio, 0, 0);
    sem_init(&sem_procesos_en_new, 0, 0);
    sem_init(&cpus_libres, 0, 0);
    sem_init(&sem_desalojo_cpus,0,0);
    sem_init(&sem_fin_compactacion,0,0);

    cola_espera_alloc = queue_create();
    cola_espera_init_proc = queue_create();

    log_info(logger, "Sincronizacion (Mutex y Semaforos) inicializada correctamente.");
}

// --------------- LIBERACION DE RECURSOS (shutdown) --------------------------

void liberar_io_estructura(void* value) {
    t_io* io = (t_io*) value;
    if (!io) return;
    if (io->socket > 0) close(io->socket);
    free(io->nombre);
    if (io->peticion_actual) free(io->peticion_actual);
    if (io->cola_peticiones) queue_destroy_and_destroy_elements(io->cola_peticiones, free);
    free(io);
}

void liberar_recurso_estructura(void* value) {
    t_recurso* r = (t_recurso*) value;
    if (!r) return;
    free(r->nombre);
    if (r->cola_bloqueados) queue_destroy(r->cola_bloqueados);
    pthread_mutex_destroy(&r->mutex_recursos);
    free(r);
}

void liberar_cpu_estructura(void* value) {
    t_cpu* cpu = (t_cpu*) value;
    if (!cpu) return;
    if (cpu->socket > 0) close(cpu->socket);
    if (cpu->socket_interrupt > 0) close(cpu->socket_interrupt);
    free(cpu);
}

 void liberar_pcb_estructura(void* value) {
    liberar_pcb((t_pcb*) value);
}

void liberar_recursos_scheduler(void) {
    if (server_fd > 0) { close(server_fd); server_fd = -1; }
    if (socket_conexion > 0) { close(socket_conexion); socket_conexion = -1; }

    pthread_mutex_lock(&mutex_lista_cpus);
    if (lista_cpus) { list_destroy_and_destroy_elements(lista_cpus, liberar_cpu_estructura); lista_cpus = NULL; }
    pthread_mutex_unlock(&mutex_lista_cpus);

    pthread_mutex_lock(&mutex_lista_ios);
    if (lista_ios) { list_destroy_and_destroy_elements(lista_ios, liberar_io_estructura); lista_ios = NULL; }
    pthread_mutex_unlock(&mutex_lista_ios);

    pthread_mutex_lock(&mutex_lista_recursos);
    if (lista_recursos) { list_destroy_and_destroy_elements(lista_recursos, liberar_recurso_estructura); lista_recursos = NULL; }
    pthread_mutex_unlock(&mutex_lista_recursos);

    pthread_mutex_lock(&mutex_cola_new);
    if (cola_new) { queue_destroy(cola_new); cola_new = NULL; }
    pthread_mutex_unlock(&mutex_cola_new);

    pthread_mutex_lock(&mutex_cola_ready);
    if (cola_ready) { queue_destroy(cola_ready); cola_ready = NULL; }
    if (colas_multinivel) {
        for (int i = 0; i < nivel_cmn; i++) {
            if (colas_multinivel[i]) queue_destroy(colas_multinivel[i]);
        }
        free(colas_multinivel);
        colas_multinivel = NULL;
    }
    pthread_mutex_unlock(&mutex_cola_ready);

    pthread_mutex_lock(&mutex_lista_blocked);
    if (lista_blocked) { list_destroy(lista_blocked); lista_blocked = NULL; }
    pthread_mutex_unlock(&mutex_lista_blocked);

    pthread_mutex_lock(&mutex_lista_susp_block);
    if (lista_susp_block) { list_destroy(lista_susp_block); lista_susp_block = NULL; }
    pthread_mutex_unlock(&mutex_lista_susp_block);

    pthread_mutex_lock(&mutex_lista_susp_ready);
    if (lista_susp_ready) { list_destroy(lista_susp_ready); lista_susp_ready = NULL; }
    pthread_mutex_unlock(&mutex_lista_susp_ready);

    // Solo referencia PCBs de lista_procesos_global: se destruye sin liberar elementos.
    pthread_mutex_lock(&mutex_lista_espera_memoria);
    if (lista_espera_memoria) { list_destroy(lista_espera_memoria); lista_espera_memoria = NULL; }
    pthread_mutex_unlock(&mutex_lista_espera_memoria);

    pthread_mutex_lock(&mutex_lista_procesos_global);
    if (lista_procesos_global) {
        list_destroy_and_destroy_elements(lista_procesos_global, liberar_pcb_estructura);
        lista_procesos_global = NULL;
    }
    pthread_mutex_unlock(&mutex_lista_procesos_global);

    if (algoritmos_colas) { string_array_destroy(algoritmos_colas); algoritmos_colas = NULL; }

    pthread_mutex_destroy(&mutex_lista_blocked);
    pthread_mutex_destroy(&mutex_lista_susp_block);
    pthread_mutex_destroy(&mutex_lista_susp_ready);
    pthread_mutex_destroy(&mutex_lista_espera_memoria);
    pthread_mutex_destroy(&mutex_cola_ready);
    pthread_mutex_destroy(&mutex_cola_new);
    pthread_mutex_destroy(&mutex_pid_counter);
    pthread_mutex_destroy(&mutex_lista_cpus);
    pthread_mutex_destroy(&mutex_lista_procesos_global);
    pthread_mutex_destroy(&mutex_lista_ios);
    pthread_mutex_destroy(&mutex_lista_recursos);
    pthread_mutex_destroy(&mutex_mem_alloc_km);
    pthread_mutex_destroy(&mutex_init_proc_km);
    pthread_mutex_destroy(&mutex_espacio_km);
    pthread_mutex_destroy(&mutex_gate_planificacion);
    pthread_cond_destroy(&cond_gate_planificacion);

    sem_destroy(&sem_eventos_memoria);
    sem_destroy(&sem_procesos_en_ready);
    sem_destroy(&sem_respuesta_espacio);
    sem_destroy(&sem_procesos_en_new);
    sem_destroy(&cpus_libres);
    sem_destroy(&sem_desalojo_cpus);
    sem_destroy(&sem_fin_compactacion);

    if (cola_espera_alloc) { queue_destroy(cola_espera_alloc); cola_espera_alloc = NULL; }
    if (cola_espera_init_proc) { queue_destroy(cola_espera_init_proc); cola_espera_init_proc = NULL; }
}