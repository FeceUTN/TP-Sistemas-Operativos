#include<stdlib.h>
#include<commons/config.h>
#include<commons/log.h>
#include<headers/conexion.h>

int server_fd=-1;
int socket_cliente;
int socket_conexion;
t_config* config;
t_log* logger;
long puerto_escucha;
long puerto_kmem;
long ip_kmem;
char* algoritmo_planificacion;

int main(int argc, char* argv[]) {
    if(argc<2){ 
        printf("Error al iniciar Kernel Schedule, falta de argumentos");
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];
    char* ruta_proceso=argv[2];

    inicializar_config(ruta_config);

    server_fd = crearServer();

    int puerto = config_get_int_value(config,"PUERTO_KERNMEM");

    socket_cliente = conectar_cliente(puerto);

    // Parte de cliente con kmemory

    socket_conexion = inicializar_conexion_kmem(ip_kmem,puerto_kmem);
    
    return 0;
}

void inicializar_config(char* ruta_config){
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
    ip_kmem=config_get_long_value(config,"IP_KMEMORY");
}// FALTAN MAS