#include "headers/conexiones.h"
#include <utils/headers/cod_ops.h>
#include <utils/headers/serializacion.h>

// Conecta al Kernel Scheduler usando la IP y puerto del archivo de config.
int conectar_scheduler(const char* tipo_str_io){
    char* ip = config_get_string_value(config, "IP_KERNEL_SCHEDULER");
    long puerto = config_get_long_value(config, "PUERTO_KERNEL_SCHEDULER");

    if (ip == NULL) {
        log_error(logger, "No se encontró IP_KERNEL_SCHEDULER en el archivo de configuración");
        return -1;
    }    
    
    int conexion_fd = crear_conexion(ip, puerto);
    
    if(conexion_fd < 0){
        log_error(logger, "No se pudo conectar con el Kernel Scheduler en %s:%ld", ip, puerto);
        return -1;
    }
    
    //Se identifica como IO
    int tipo_cliente = HSK_IO;
    send(conexion_fd, &tipo_cliente, sizeof(int), MSG_NOSIGNAL);
    
    //Envía el nombre del tipo de IO
    int largo = strlen(tipo_str_io) + 1; // incluye '\0'
    send(conexion_fd, &largo, sizeof(int), MSG_NOSIGNAL);
    send(conexion_fd, tipo_str_io, largo, MSG_NOSIGNAL);

    log_info(logger, "## Conectado a Kernel Scheduler");
    
    return conexion_fd;
}