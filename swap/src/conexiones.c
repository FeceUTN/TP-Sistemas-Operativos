
#include <headers/conexiones.h>

int iniciar_conexion_kmem(char* ip, long puerto){
    int socket = crear_conexion(ip,puerto);
    if(socket<0){
        log_error(logger,"Fallo en conexion con Kernel Memory");
        return -1;
    }
    log_info(logger,"## Conectado a Kernel Memory, IP: %s ; PUERTO: %ld", ip, puerto);
    return socket;
}