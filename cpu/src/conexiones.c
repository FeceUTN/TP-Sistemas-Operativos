#include "headers/conexiones.h"

int conectar_kernel_memory(){
    char* ip = config_get_string_value(config, "IP_KERNEL_MEMORY");
    long puerto = config_get_long_value(config, "PUERTO_KERNEL_MEMORY");
    
    int conexion_fd = crear_conexion(ip, puerto);
    if(conexion_fd < 0){
        log_error(logger, "No se pudo conectar con el Kernel Memory en %s:%ld", ip, puerto);
        return -1;
    }
    log_info(logger, "Conexion exitosa con el Kernel Memory en %s:%ld", ip, puerto);
    return conexion_fd;
}

int conectar_kernel_scheduler(){
    char* ip = config_get_string_value(config, "IP_KERNEL_SCHEDULER");
    long puerto = config_get_long_value(config, "PUERTO_KERNEL_SCHEDULER");
    
    int conexion_fd = crear_conexion(ip, puerto);
    if(conexion_fd < 0){
        log_error(logger, "No se pudo conectar con el Kernel Scheduler en %s:%ld", ip, puerto);
        return -1;
    }
    log_info(logger, "Conexion exitosa con el Kernel Scheduler en %s:%ld", ip, puerto);
    return conexion_fd;
}

int conectar_memory_stick(){
    char* ip = config_get_string_value(config, "IP_MEMORY_STICK");
    long puerto = config_get_long_value(config, "PUERTO_MEMORY_STICK");
    
    int conexion_fd = crear_conexion(ip, puerto);
    if(conexion_fd < 0){
        log_error(logger, "No se pudo conectar con la Memory Stick en %s:%ld", ip, puerto);
        return -1;
    }
    log_info(logger, "Conexion exitosa con la Memory Stick en %s:%ld", ip, puerto);
    return conexion_fd;
}