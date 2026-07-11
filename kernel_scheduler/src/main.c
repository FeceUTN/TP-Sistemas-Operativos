#include"headers/main.h"

int main(int argc, char* argv[]) {
    if(argc<3){ 
        printf("Error al iniciar Kernel Schedule, falta de argumentos");
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];
    char* ruta_proceso=argv[2];

    inicializar_recursos(ruta_config);
    inicializar_semaforos();

    server_fd = crear_server();

    int puerto = config_get_int_value(config,"PUERTO_KMEMORY");
    socket_conexion = iniciar_conexion_kmem(ip_kmem,puerto);

    //iniciar plani largo con un hilo
    pthread_t hilo_planilargo, hilo_planimediano, hilo_planicorto;
    pthread_create(&hilo_planilargo,NULL,planificador_largo,NULL);
    pthread_detach(hilo_planilargo);
    pthread_create(&hilo_planimediano, NULL, planificador_mediano, NULL);
    pthread_detach(hilo_planimediano);
    pthread_create(&hilo_planicorto,NULL,planificador_corto,NULL);
    pthread_detach(hilo_planicorto);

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
    //plantear poner una lista de procesos globales por bsod
    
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

    log_info(logger, "## (%d) Se crea el proceso Estado: NEW", pcb->PID);

    pthread_mutex_lock(&mutex_cola_new);
    queue_push(cola_new, pcb);
    pthread_mutex_unlock(&mutex_cola_new);

    sem_post(&sem_procesos_en_new);
}

void inicializar_semaforos() {
    pthread_mutex_init(&mutex_lista_blocked, NULL);
    pthread_mutex_init(&mutex_lista_susp_block, NULL);
    pthread_mutex_init(&mutex_lista_susp_ready, NULL);
    pthread_mutex_init(&mutex_cola_ready, NULL);
    pthread_mutex_init(&mutex_cola_new, NULL);
    pthread_mutex_init(&mutex_pid_counter, NULL);
    pthread_mutex_init(&mutex_lista_cpus, NULL);

    sem_init(&sem_eventos_memoria, 0, 0); 
    sem_init(&sem_procesos_en_ready, 0, 0); 
    sem_init(&sem_respuesta_espacio, 0, 0);
    sem_init(&sem_respuesta_alloc, 0, 0);   
    sem_init(&sem_procesos_en_new, 0, 0);   
    sem_init(&cpus_libres, 0, 0);

    log_info(logger, "Sincronización (Mutex y Semáforos) inicializada correctamente.");
}