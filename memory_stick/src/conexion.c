#include "headers/conexion.h"

extern t_config* config;
extern t_log* logger;

int conectar_kernel_memory(){
    char* ip = config_get_string_value(config, "IP_KERNEL_MEMORY");
    long puerto = config_get_long_value(config, "PUERTO_KERNEL_MEMORY");
    
    int conexion_fd = crear_conexion(ip, puerto);
    if(conexion_fd < 0){
        log_error(logger, "No se pudo conectar con el Kernel Memory en %s:%ld", ip, puerto);
        return -1;
    }
    log_info(logger, "## Conectado a Kernel Memory"); 
    return conexion_fd;
}

int crear_server(){
    long puerto = config_get_long_value(config, "PUERTO_ESCUCHA");
    int server_fd = iniciar_servidor(puerto);
    if(server_fd < 0){
        log_error(logger, "No se pudo iniciar el servidor");
        return -1;
    }
    log_info(logger, "Servidor de Memory Stick iniciado en puerto: %ld", puerto);
    return server_fd;
}

int conectar_cliente(int server_fd){
    int cliente_fd = esperar_cliente(server_fd);
    if(cliente_fd < 0){
        log_error(logger, "No se pudo aceptar la conexion del cliente (CPU)");
        return -1;
    }
    int id_cpu = 1;  // mock 
    log_info(logger, "## CPU %d Conectada", id_cpu);
    return cliente_fd;
}
