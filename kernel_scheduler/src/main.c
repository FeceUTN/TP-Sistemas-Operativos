#include"headers/main.h"

int main(int argc, char* argv[]) {
    if(argc<2){ 
        printf("Error al iniciar Kernel Schedule, falta de argumentos");
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];
    char* ruta_proceso=argv[2];

    inicializar_recursos(ruta_config);

    server_fd = crear_server();

    int puerto = config_get_int_value(config,"PUERTO_KMEMORY");

    socket_cliente = conectar_cliente(server_fd);

    // Parte de cliente con kmemory

    socket_conexion = iniciar_conexion_kmem(ip_kmem,puerto);

    //iniciar plani largo con un hilo
    pthread_t hilo_planilargo, hilo_planicorto;
    pthread_create(&hilo_planilargo,NULL,planificador_largo,NULL);
    pthread_detach(hilo_planilargo);
    pthread_create(&hilo_planicorto,NULL,planificador_corto,NULL);
    pthread_detach(hilo_planicorto);

    // logica de atender cpu en varios hilos: En un bucle
    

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
    
    log_info(logger, "Recursos del Scheduler inicializados. Algoritmo principal: %s", algoritmo_planificacion);

}