#include "headers/main.h"

void inicializarRecursosKMemory(char* ruta_config);

int main(int argc, char* argv[]) {

    t_log* logger = NULL;
    t_config* config = NULL;
    long puerto_escucha = 0;
    t_dictionary* tabla_procesos = NULL;

    if(argc<2){ 
        printf("Error al iniciar Kernel Memory, falta de argumentos\n");
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];
    inicializarRecursosKMemory(ruta_config);
    int server_fd = crearServer();
    int cliente_fd = conectarCliente(server_fd);

    printf("Cliente de socket: %d", cliente_fd);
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

    tabla_procesos = dictionary_create();
}