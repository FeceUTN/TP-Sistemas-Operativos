#include"headers/conexion.h"
int crear_server(){
    long puerto = config_get_long_value(config, "PUERTO_ESCUCHA");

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

void* atender_cliente(void* arg){
    int socket_cliente = *(int*) arg;
    free(arg);

    int opcode;
    int bytes=recv(socket_cliente,&opcode,sizeof(int),MSG_WAITALL);
    if(bytes<0){
        //mens error
        close(socket_cliente);
        return NULL;
    }

    switch(opcode){
        case HSK_CPU:
            manejar_conexion_cpu(socket_cliente);
            break;

        case HSK_IO:
            manejar_conexion_io(socket_cliente);
            break;

        default:
            //error
            close(socket_cliente);
            break;
    }
    return NULL;
}

void manejar_conexion_cpu(int socket_cliente){
    int cpu_id;
    int bytes = recv(socket_cliente,&cpu_id,sizeof(int), MSG_WAITALL); //rev
    //log

    if(bytes<0){
        //log error
        return;
    }

    int activo=1;
    while(activo){
        int codigo_op;
        t_paquete* paquete = recibir_paquete(socket_cliente);

        if(paquete==NULL){
            //log error
            break;
        }

        switch(codigo_op){ //desempaquetar
            case SYS_INIT_PROC:{
                t_paquete_proceso* paquete_proc = desempaquetar_proceso(paquete);
                gestionar_creacion_proceso(paquete_proc->path, paquete_proc->prioridad);
                free(paquete_proc);
                break;
            }

        }

        eliminar_paquete(paquete);

    }
    close(socket_cliente);
}

void manejar_conexion_io(int socket_cliente){
    int tamaño_nombre;
    int bytes = recv(socket_cliente,&tamaño_nombre,sizeof(int),MSG_WAITALL);

    char* nombre_io = malloc(tamaño_nombre);
    recv(socket_cliente, nombre_io,tamaño_nombre,MSG_WAITALL);

    //log info

    //otras cosas

    free(nombre_io);
}