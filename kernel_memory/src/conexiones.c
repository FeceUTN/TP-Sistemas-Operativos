#include "headers/conexiones.h"

int crearServer(){
    long puerto = config_get_long_value(config, "PUERTO_ESCUCHA");
    int server_fd = iniciar_servidor(puerto);
    if(server_fd < 0){
        log_error(logger, "No se pudo iniciar el servidor");
        return -1;
    }
    log_info(logger, "Servidor iniciado en puerto: %ld", puerto);
    return server_fd;
}

int conectarCliente(int server_fd){
    int cliente_fd = esperar_cliente(server_fd);
    if(cliente_fd < 0){
        log_error(logger, "No se pudo aceptar la conexion del cliente");
        return -1;
    }
    log_info(logger, "Se conecta un cliente");
    return cliente_fd;
}

void manejoServer(int server_fd){
    log_info(logger, "Servidor escuchando...");
    pthread_t* hilo_cliente;

    while(1){
        int cliente_fd = conectarCliente(server_fd);
        
        if (cliente_fd == -1) {
            continue;
        }

        int* fd_ptr = malloc(sizeof(int));
        if (fd_ptr == NULL) {
            close(cliente_fd);
            continue;
        }
        *fd_ptr = cliente_fd;

        if(pthread_create(&hilo_cliente, NULL, atender_cliente_nuevo, (void*) fd_ptr) != 0){
            LOG_ERROR(logger, "Error al crear hilo");
            free(fd_ptr);
            close(cliente_fd);
            continue;
        }
        pthread_detach(hilo_cliente);
    }
}

void* atender_cliente_nuevo(void* arg){ //TODO: Atender diferentes modulos 
    int cliente_fd = *(int*) arg;
    int resultado;
    free(arg); 

    t_paquete* paquete = recibir_paquete(cliente_fd);
    
    if(paquete == NULL){
        close(cliente_fd);
        return NULL;
    }

    switch (paquete->codigo_operacion)
    {
    case CPU:
        resultado = manejoCPU(cliente_fd);
        break;

    case MSTICK:
        break;
    
    case KSCHEDULER:
        resultado = manejoKScheduler(cliente_fd);
        break;

    case SWAP:
        break;
    
    default:
        LOG_ERROR(logger, "Operacion desconocida o cliente no autorizado");
        eliminar_paquete(paquete);
        close(cliente_fd);
        break;
    }
    
    return NULL;
}

int manejoKScheduler(int cliente_fd){

}

int manejoMStick(int cliente_fd){ // CHECK 3
    
}

int manejoCPU(int cliente_fd) {
    t_paquete* paquete;
    int codop;

    int valor_inicial = espacioLibre();
    t_buffer* buffer_inicial = crear_buffer(sizeof(int));
    agregar_a_buffer(buffer_inicial, &valor_inicial, sizeof(int));
    empaquetar(buffer_inicial, cliente_fd, OPKM_MEM_LIBRE);

    while (1) {
        

        t_buffer* buffer_bucle = crear_buffer(sizeof(int));
        agregar_a_buffer(buffer_bucle, &nuevo_valor, sizeof(int));
        empaquetar(buffer_bucle, cliente_fd, nuevo_codigo_operacion);
    }
    
    return 0;
}

int manejoSwap(int cliente_fd){ // CHECK 3
    
}