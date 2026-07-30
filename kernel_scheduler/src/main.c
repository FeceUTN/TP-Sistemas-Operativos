#include"headers/main.h"

int main(int argc, char* argv[]) {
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

    crear_primer_proceso(ruta_proceso);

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
    algoritmo_planificacion = config_get_string_value(config, "PLANIFICATION_ALGORITHM");
    algoritmos_colas = config_get_array_value(config, "QUEUES_ALGORITHMS");
    
    nivel_cmn = 0;
    while(algoritmos_colas[nivel_cmn] != NULL){
        nivel_cmn++;
    }
    colas_multinivel = malloc(sizeof(t_queue*) * nivel_cmn);
    for(int i = 0; i < nivel_cmn; i++){
        colas_multinivel[i] = queue_create();
    }

    quantum_rr = config_get_int_value(config, "RR_QUANTUM");
    desalojo_colas = config_get_string_value(config, "QUEUE_PREEMPTION");
    tiempo_suspension = config_get_int_value(config, "SUSPENSION_TIMEOUT");

    cola_new = queue_create();
    cola_ready = queue_create();
    colas_multinivel = queue_create();
    lista_cpus = list_create();
    lista_ios = list_create();
    lista_blocked = list_create();
    lista_recursos = list_create();
    lista_susp_block = list_create();
    lista_susp_ready = list_create();
    lista_procesos_global = list_create();
    
    log_info(logger, "Recursos del Scheduler inicializados. Algoritmo principal: %s", algoritmo_planificacion);

}

void crear_primer_proceso(char* ruta){
    t_pcb* pcb = malloc(sizeof(t_pcb));
    pid_counter=0;
    pcb->estado=NEW;
    pcb->path=string_duplicate(ruta);
    pcb->PID=0;
    pcb->prioridad=0;
    pcb->prioridad_original=0;

    pthread_mutex_lock(&mutex_lista_procesos_global);
    list_add(lista_procesos_global,pcb);
    pthread_mutex_unlock(&mutex_lista_procesos_global);

    log_info(logger, "## (%d) Se crea el proceso - Estado: NEW", pcb->PID);

    t_buffer* buffer = malloc(sizeof(t_buffer));
    int length_path = strlen(ruta) + 1;
    buffer->size = sizeof(uint32_t) + sizeof(int) + length_path;
    buffer->stream = malloc(buffer->size);

    int offset = 0;
    int pid_cero = 0;
    memcpy(buffer->stream + offset, &pid_cero, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer->stream + offset, &length_path, sizeof(int));
    offset += sizeof(int);
    memcpy(buffer->stream + offset, pcb->path, length_path);

    empaquetar(buffer, socket_conexion, OPKM_INIT_PROC);

    sem_wait(&sem_respuesta_init_proc); 

    if(respuesta_init_proc != 1){
        log_error(logger, "Kernel Memory rechazó la inicialización del proceso inicial (PID 0)");
        if(pcb->path) free(pcb->path);
        free(pcb);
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
    pthread_mutex_init(&mutex_planificacion_frenada,NULL);
    pthread_mutex_init(&mutex_lista_ios, NULL);
    pthread_mutex_init(&mutex_lista_recursos, NULL);
    pthread_mutex_init(&mutex_mem_alloc_km, NULL);
    pthread_mutex_init(&mutex_init_proc_km, NULL);

    sem_init(&sem_eventos_memoria, 0, 0); 
    sem_init(&sem_procesos_en_ready, 0, 0); 
    sem_init(&sem_respuesta_espacio, 0, 0);
    sem_init(&sem_respuesta_alloc, 0, 0);   
    sem_init(&sem_procesos_en_new, 0, 0);   
    sem_init(&cpus_libres, 0, 0);
    sem_init(&sem_desalojo_cpus,0,0);
    sem_init(&sem_fin_compactacion,0,0);

    log_info(logger, "Sincronización (Mutex y Semáforos) inicializada correctamente.");
}