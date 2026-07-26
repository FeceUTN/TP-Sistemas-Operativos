#include "headers/conexiones.h"
#include "headers/coordinacion.h"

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
    pthread_t hilo_cliente;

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
            log_error(logger, "Error al crear hilo");
            free(fd_ptr);
            close(cliente_fd);
            continue;
        }
        pthread_detach(hilo_cliente);
    }
}

void* atender_cliente_nuevo(void* arg){
    int cliente_fd = *(int*) arg;
    free(arg);

    t_paquete* paquete = recibir_paquete(cliente_fd);
    
    if(paquete == NULL){
        close(cliente_fd);
        return NULL;
    }

    int resultado = 0;
    uint32_t cpu_id = 0;

    switch (paquete->codigo_operacion)
    {
    case CPU:
        leer_de_buffer(paquete->buffer, &cpu_id, sizeof(uint32_t));
        log_info(logger, "## CPU %u Conectada", cpu_id);
        eliminar_paquete(paquete);
        resultado = manejoCPU(cliente_fd, cpu_id);
        if(resultado < 0){
            log_error(logger, "Error en la CPU id:%d", cpu_id);
        return NULL;
        }
        break;

    case MSTICK:
        uint32_t tamanio_stick;
        leer_de_buffer(paquete->buffer, &tamanio_stick, sizeof(uint32_t));
        log_info(logger, "## Memory Stick de %u bytes Conectada", tamanio_stick);
        eliminar_paquete(paquete);
        manejoMStick(cliente_fd, tamanio_stick);
        break;
    
    case KSCHEDULER:
        fd_KScheduler = cliente_fd;
        log_info(logger, "## Kernel Scheduler Conectado - FD del socket: %d", fd_KScheduler);
        resultado = manejoKScheduler(cliente_fd);
        if(resultado < 0){
            log_error(logger, "Error en Kernel Scheduler");
        return NULL;
        }
        break;

    case SWAP:
        uint32_t tamanio_bloque;
        uint32_t tamanio_total_swap;
        leer_de_buffer(paquete->buffer, &tamanio_bloque, sizeof(uint32_t));
        leer_de_buffer(paquete->buffer, &tamanio_total_swap, sizeof(uint32_t));
        eliminar_paquete(paquete);

        pthread_mutex_lock(&mutex_swap_info);
        swap_info = malloc(sizeof(t_swap));
        swap_info->fd = cliente_fd;
        swap_info->tamanio_bloque = tamanio_bloque;
        swap_info->tamanio_total = tamanio_total_swap;
        swap_info->cant_bloques = tamanio_total_swap / tamanio_bloque;
        swap_info->bitmap_bloques = calloc(swap_info->cant_bloques, 1);
        pthread_mutex_unlock(&mutex_swap_info);

        log_info(logger, "## SWAP Conectado");
        manejoSwap(cliente_fd);
        break;
    
    default:
        log_error(logger, "Operacion desconocida o cliente no autorizado");
        eliminar_paquete(paquete);
        close(cliente_fd);
        break;
    }
    return NULL;    
}

int manejoKScheduler(int cliente_fd){
    int respuesta;

    int valor_inicial = espacioLibre();
    t_buffer* buffer_inicial = crear_buffer(sizeof(int));
    agregar_a_buffer(buffer_inicial, &valor_inicial, sizeof(int));
    empaquetar(buffer_inicial, cliente_fd, OPKM_MEM_LIBRE);

    while (1) {
        t_paquete* paquete = recibir_paquete(cliente_fd);
        if(paquete == NULL){
            close(cliente_fd);
            return -1;
        }

        switch (paquete->codigo_operacion){
            case OPKM_MEM_LIBRE:
                respuesta = espacioLibre();
                break;
            default:
                log_error(logger, "Operacion desconocida");
                respuesta = -1;
                break;
        }
        t_buffer* mensaje = crear_buffer(sizeof(int));
        agregar_a_buffer(mensaje, &respuesta, sizeof(int));
        empaquetar(mensaje, cliente_fd, paquete->codigo_operacion);
    }
    return 0;
}

int manejoMStick(int cliente_fd, uint32_t tamanio_stick){
    t_memory_stick* stick = malloc(sizeof(t_memory_stick));
    stick->fd = cliente_fd;
    stick->tamanio = tamanio_stick;
    
    pthread_mutex_lock(&mutex_lista_sticks);
    uint32_t base_acumulada = 0;
    for (int i = 0; i < list_size(lista_memory_sticks); i++) {
        t_memory_stick* s = list_get(lista_memory_sticks, i);
        base_acumulada += s->tamanio;
    }
    stick->base_global = base_acumulada;
    list_add(lista_memory_sticks, stick);
    pthread_mutex_unlock(&mutex_lista_sticks);

    notificar_stick_KScheduler(tamanio_stick);

    int polling = 1;
    while (polling) {
        t_paquete* paquete = recibir_paquete(cliente_fd);
        if (paquete == NULL) {
            log_error(logger, "Error: Memory Stick desconectado inesperadamente");
            pthread_mutex_lock(&mutex_lista_sticks);
            for (int i = 0; i < list_size(lista_memory_sticks); i++) {
                t_memory_stick* s = list_get(lista_memory_sticks, i);
                if (s->fd == cliente_fd) {
                    list_remove(lista_memory_sticks, i);
                    free(s);
                    break;
                }
            }
            pthread_mutex_unlock(&mutex_lista_sticks);
            notificar_memoria_corrupta();
            polling = 0;
            continue;
        }
        eliminar_paquete(paquete);
    }
 
    close(cliente_fd);
    return 0;
}

int manejoCPU(int cliente_fd, uint32_t cpu_id) {
    int respuesta;

    while (1) {
        t_paquete* paquete = recibir_paquete(cliente_fd);
        if (paquete == NULL) {
            close(cliente_fd);
            return -1;
        }

        switch (paquete->codigo_operacion) {
            case OP_MEMORY_READ: {
                uint32_t pid, dir_logica, tamanio;
                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &dir_logica, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &tamanio, sizeof(uint32_t));

                void* datos = malloc(tamanio);
                pthread_mutex_lock(&mutex_tabla_procesos);
                respuesta = lectura(pid, dir_logica, tamanio, datos);
                pthread_mutex_unlock(&mutex_tabla_procesos);

                t_buffer* msg = crear_buffer(sizeof(int) + (respuesta == 0 ? tamanio : 0));
                agregar_a_buffer(msg, &respuesta, sizeof(int));
                if (respuesta == 0) {
                    agregar_a_buffer(msg, datos, tamanio);
                }
                free(datos);
                empaquetar(msg, cliente_fd, OPCPU_READ);
                break;
            }
            case OPCPU_WRITE: {
                uint32_t pid, dir_logica, tamanio;
                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &dir_logica, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &tamanio, sizeof(uint32_t));

                void* datos = malloc(tamanio);
                leer_de_buffer(paquete->buffer, datos, tamanio);

                pthread_mutex_lock(&mutex_tabla_procesos);
                respuesta = escritura(pid, dir_logica, tamanio, datos);
                pthread_mutex_unlock(&mutex_tabla_procesos);
                free(datos);

                t_buffer* msg = crear_buffer(sizeof(int));
                agregar_a_buffer(msg, &respuesta, sizeof(int));
                empaquetar(msg, cliente_fd, OPCPU_WRITE);
                break;
            }
            case OP_FETCH_INSTRUCCION: {
                uint32_t pid, pc;
                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &pc, sizeof(uint32_t));
                
                pthread_mutex_lock(&mutex_tabla_procesos);
                t_proceso* proc = obtener_proceso(pid);
                if (proc != NULL) {
                    enviar_instruccion_proceso(cliente_fd, proc, pc);
                } else {
                    int err = -1;
                    uint32_t len = 0;
                    t_buffer* msg = crear_buffer(sizeof(int) + sizeof(uint32_t));
                    agregar_a_buffer(msg, &err, sizeof(int));
                    agregar_a_buffer(msg, &len, sizeof(uint32_t));
                    empaquetar(msg, cliente_fd, OP_FETCH_INSTRUCCION);
                }
                pthread_mutex_unlock(&mutex_tabla_procesos);
                break;
            }
            case OP_CONTEXT_REQUEST: {
                uint32_t pid;
                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                
                pthread_mutex_lock(&mutex_tabla_procesos);
                t_proceso* proc = obtener_proceso(pid);
                if (proc != NULL) {
                    enviar_contexto_proceso(cliente_fd, proc);
                } else {
                    int err = -1;
                    t_buffer* msg = crear_buffer(sizeof(int));
                    agregar_a_buffer(msg, &err, sizeof(int));
                    empaquetar(msg, cliente_fd, OP_CONTEXT_REQUEST);
                }
                pthread_mutex_unlock(&mutex_tabla_procesos);
                break;
            }
            case OP_CONTEXT_UPDATE: {
                uint32_t pid;
                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                
                pthread_mutex_lock(&mutex_tabla_procesos);
                t_proceso* proc = obtener_proceso(pid);
                if (proc != NULL) {
                    uint32_t tamanio_ctx = paquete->buffer->size - sizeof(uint32_t);
                    void* datos_ctx = malloc(tamanio_ctx);
                    leer_de_buffer(paquete->buffer, datos_ctx, tamanio_ctx);
                    actualizar_contexto_proceso(proc, datos_ctx);
                    free(datos_ctx);

                    int ok = 0;
                    t_buffer* msg = crear_buffer(sizeof(int));
                    agregar_a_buffer(msg, &ok, sizeof(int));
                    empaquetar(msg, cliente_fd, OP_CONTEXT_UPDATE);
                } else {
                    int err = -1;
                    t_buffer* msg = crear_buffer(sizeof(int));
                    agregar_a_buffer(msg, &err, sizeof(int));
                    empaquetar(msg, cliente_fd, OP_CONTEXT_UPDATE);
                }
                pthread_mutex_unlock(&mutex_tabla_procesos);
                break;
            }
            default: {
                log_error(logger, "Operacion desconocida");
                respuesta = -1;
                t_buffer* mensaje = crear_buffer(sizeof(int));
                agregar_a_buffer(mensaje, &respuesta, sizeof(int));
                empaquetar(mensaje, cliente_fd, paquete->codigo_operacion);
                break;
            }
        }
        eliminar_paquete(paquete);
    }
    return 0;
}

int manejoSwap(int cliente_fd){
    while (1) {
        t_paquete* paquete = recibir_paquete(cliente_fd);
        if (paquete == NULL) {
            log_error(logger, "SWAP desconectado inesperadamente");
            pthread_mutex_lock(&mutex_swap_info);
            if (swap_info != NULL) {
                free(swap_info->bitmap_bloques);
                free(swap_info);
                swap_info = NULL;
            }
            pthread_mutex_unlock(&mutex_swap_info);
            close(cliente_fd);
            return -1;
        }
        eliminar_paquete(paquete);
    }
    return 0;
}

void notificar_stick_KScheduler(uint32_t tamanio_stick){
    if (fd_KScheduler < 0){
        log_error(logger, "Error: No pudo notificarse al scheduler");
        return;
    } 
    int espacio = espacioLibre();
    t_buffer* buffer = crear_buffer(sizeof(int));
    agregar_a_buffer(buffer, &espacio, sizeof(int));
    empaquetar(buffer, fd_KScheduler, OPKM_MEM_LIBRE);
}

void notificar_memoria_corrupta(void) {
    if (fd_KScheduler < 0){
        log_error(logger, "Error: No pudo notificarse al scheduler");
        return;
    } 
    t_buffer* buffer = crear_buffer(0);
    empaquetar(buffer, fd_KScheduler, OPKM_MEM_CORRUPTA);
    log_error(logger, "## Memory Stick desconectado - Memoria corrupta");
}

int solicitar_compactacion_KScheduler(void) {
    if (fd_KScheduler < 0) {
        log_error(logger, "Error: sin conexion con el Scheduler para compactar");
        return -1;
    }

    t_buffer* buf = crear_buffer(0);
    empaquetar(buf, fd_KScheduler, OPKM_COMPACTAR);

    t_paquete* resp = recibir_paquete(fd_KScheduler);
    if (resp == NULL) return -1;

    int ok = (resp->codigo_operacion == OPKM_COMPACTAR_OK) ? 0 : -1;
    eliminar_paquete(resp);
    return ok;
}

int notificar_fin_compactacion_KScheduler(void) {
    if (fd_KScheduler < 0) return -1;
    t_buffer* buf = crear_buffer(0);
    empaquetar(buf, fd_KScheduler, OPKM_FIN_COMPACTACION);
    return 0;
}