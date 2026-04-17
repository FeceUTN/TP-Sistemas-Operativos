#include "headers/main.h"
#include "headers/conexiones.h"

void inicializarRecursosCPU(char* ruta_config);

int main(int argc, char* argv[]) {
    if(argc<2){ 
        printf("Error al iniciar Cpu, falta de argumentos\n");
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];
    inicializarRecursosCPU(ruta_config);

    int conexion_kernel_memory = conectar_kernel_memory();
    int conexion_kernel_scheduler = conectar_kernel_scheduler();
    int conexion_memory_stick = conectar_memory_stick();
    return 0;
}


void inicializarRecursosCPU(char* ruta_config){
    config=config_create(ruta_config);

    char* config_log_level_str = config_get_string_value(config, "LOG_LEVEL");
    if(config_log_level_str != NULL){
        t_log_level nivel = log_level_from_string(config_log_level_str);
        logger = log_create("Cpu.log", "CPU", true, nivel);
    }else{
        logger = log_create("Cpu.log", "CPU", true, LOG_LEVEL_INFO);
    }
    ip_kernel_memory=config_get_string_value(config,"IP_KERNEL_MEMORY");
    puerto_kernel_memory=config_get_long_value(config,"PUERTO_KERNEL_MEMORY");
    puerto_kernel_scheduler=config_get_long_value(config,"PUERTO_KERNEL_SCHEDULER");
    puerto_memory_stick=config_get_long_value(config,"PUERTO_MEMORY_STICK");
    log_info(logger, "Puerto de KM: %ld", puerto_kernel_memory);
    log_info(logger, "Puerto de KS: %ld", puerto_kernel_scheduler);
    log_info(logger, "Puerto de MS: %ld", puerto_memory_stick);
}