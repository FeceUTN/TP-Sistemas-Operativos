#include "headers/main.h"

int main(int argc, char* argv[]) {

    if(argc<1){ 
        printf("Error al iniciar Kernel Memory, falta de argumentos");
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];
    inicializarRecursosKMemory(ruta_config);
    int server_fd = crearServer();
    int cliente_fd = conectarCliente();

    return 0;
}

void inicializarRecursosKMemory(char* ruta_config){
    config=config_create(ruta_config);

    char* config_log_level_str = config_get_string_value(config, "LOG_LEVEL");
    if(config_log_level_str != NULL){
        t_log_level nivel = log_level_from_string(config_log_level_str);
        logger = log_create("KMemory.log", "KMemory", true, nivel);
    }else{
        logger = log_create("KMemory.log", "KMemory", true, LOG_LEVEL_INFO);
    }
    puerto_escucha=config_get_long_value(config,"PUERTO_ESCUCHA");
}