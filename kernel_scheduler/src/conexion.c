#include<headers/conexion.h>

int crear_server(){
    long puerto = config_get_long_value(config, "PUERTO_KERNSCHEDULE");

    int server_fd = iniciar_servidor(puerto);
    if(server_fd < 0){
        log_error(logger, "No se pudo iniciar el servidor");
        return -1;
    }
    log_info(logger, "Servidor iniciado en puerto: %ld", puerto);
    return server_fd;
}


int conectar_cliente(int server_fd){
    int cliente_fd = esperar_cliente(server_fd);
    if(cliente_fd < 0){
        log_error(logger, "No se pudo aceptar la conexion del cliente");
        return -1;
    }
    return cliente_fd;
}

int iniciar_conexion_kmem(char* ip, long puerto){
    int socket = crear_conexion(ip,puerto);
    if(socket<0){
        log_error(logger,"Fallo en conexion con Kernel Memory");
        return -1;
    }
    log_info(logger,"## Conectado a Kernel Memory, IP: %s ; PUERTO: %ld", ip, puerto);
    return socket;
}