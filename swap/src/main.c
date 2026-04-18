#include <headers/main.h>

int main(int argc, char* argv[]) {
    if(argc<1){ 
        printf("Error al iniciar Swap, falta de argumentos\n");
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];
    inicializarRecursosSwap(ruta_config);
    int KMemory_fd = iniciar_conexion_kmem(ip_kmemory, puerto_kmemory);

    return 0;
}

void inicializarRecursosSwap(char* ruta_config){
    config=config_create(ruta_config);

    char* config_log_level_str = config_get_string_value(config, "LOG_LEVEL");
    if(config_log_level_str != NULL){
        t_log_level nivel = log_level_from_string(config_log_level_str);
        logger = log_create("Swap.log", "Swap", true, nivel);
    }else{
        logger = log_create("Swap.log", "Swap", true, LOG_LEVEL_INFO);
    }
    ip_kmemory = config_get_string_value(config, "IP_KMEMORY");
    puerto_kmemory = config_get_long_value(config, "PUERTO_KMEMORY");
}