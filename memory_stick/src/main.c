#include<headers/main.h>

int main(int argc, char* argv[]) {

    if(argc < 3){ 
        printf("Error al iniciar Memory Stick, faltan argumentos\n");
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];
    int tamano_memoria = atoi(argv[2]);

    inicializar_recursos_ms(ruta_config);

    void* memoria_principal = malloc(tamano_memoria);
    if(memoria_principal == NULL){
        log_error(logger, "Fallo al reservar %d bytes de memoria", tamano_memoria);
        return EXIT_FAILURE;
    }
    log_info(logger, "Memoria de %d bytes reservada correctamente", tamano_memoria);

    int conexion_kernel_memory = conectar_kernel_memory();
    int server_fd = crear_server();

    while(1){
        int cliente_cpu = conectar_cliente(server_fd);
        
        // Aca hay que usar un hilo por cada cpu
    }

    free(memoria_principal);
    return 0;
}

void inicializar_recursos_ms(char* ruta_config){
    config = config_create(ruta_config);

    char* config_log_level_str = config_get_string_value(config, "LOG_LEVEL");
    if(config_log_level_str != NULL){
        t_log_level nivel = log_level_from_string(config_log_level_str);
        logger = log_create("MemoryStick.log", "MemoryStick", true, nivel);
    }else{
        logger = log_create("MemoryStick.log", "MemoryStick", true, LOG_LEVEL_INFO);
    }

    long puerto_kernel_memory = config_get_long_value(config, "PUERTO_KERNEL_MEMORY");
    long puerto_escucha = config_get_long_value(config, "PUERTO_ESCUCHA");
    
    log_info(logger, "Puerto de KM: %ld", puerto_kernel_memory);
    log_info(logger, "Puerto de escucha propio: %ld", puerto_escucha);
}