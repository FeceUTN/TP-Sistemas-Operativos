#include "headers/conexiones.h"
#include "headers/coordinacion.h"
#include <commons/collections/queue.h>
#include <semaphore.h>
#include <stdbool.h>

pthread_mutex_t mutex_envio_scheduler = PTHREAD_MUTEX_INITIALIZER;
static t_queue* cola_peticiones_scheduler = NULL;
static pthread_mutex_t mutex_cola_peticiones_scheduler;
static sem_t sem_peticiones_scheduler;
static sem_t sem_compactacion_ok;
static volatile bool scheduler_desconectado = false;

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

    log_info(logger, "Recibiendo paquete");

    t_paquete* paquete = recibir_paquete(cliente_fd);
    log_info(logger, "Paquete recibido");

    if(paquete == NULL){
        log_error(logger, "Error: paquete vacio o corrupto");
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
        eliminar_paquete(paquete);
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
        if(tamanio_bloque > 0) {
            swap_info->cant_bloques = tamanio_total_swap / tamanio_bloque;
        } else {
            log_error(logger, "Division entre cero");
            swap_info->cant_bloques = 0;
        }
        swap_info->bitmap_bloques = calloc(swap_info->cant_bloques, 1);
        swap_info->proximo_bloque_libre = 0;
        pthread_mutex_unlock(&mutex_swap_info);

        log_info(logger, "## SWAP Conectado");
        break;
    
    default:
        log_error(logger, "Operacion desconocida o cliente no autorizado");
        eliminar_paquete(paquete);
        close(cliente_fd);
        break;
    }
    return NULL;    
}

static void procesar_peticion_scheduler(int cliente_fd, t_paquete* paquete){
        switch (paquete->codigo_operacion){
            
            case OPKM_MEM_LIBRE: {
                int respuesta = espacioLibre();
                t_buffer* mensaje = crear_buffer(sizeof(int));
                agregar_a_buffer(mensaje, &respuesta, sizeof(int));
                pthread_mutex_lock(&mutex_envio_scheduler);
                empaquetar(mensaje, cliente_fd, OPKM_RESPUESTA_ESPACIO);
                pthread_mutex_unlock(&mutex_envio_scheduler);
                break;
            }
            
            case OPKM_INIT_PROC: {
                uint32_t pid;
                int length_path;

                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &length_path, sizeof(int));

                char* path = malloc(length_path);
                leer_de_buffer(paquete->buffer, path, length_path);

                t_proceso* proc = crear_proceso(pid, path);
                int respuesta = 0;
                
                if (proc != NULL) {
                    agregar_proceso(proc);
                    respuesta = 1; 
                }
                free(path);

                t_buffer* mensaje = crear_buffer(sizeof(int));
                agregar_a_buffer(mensaje, &respuesta, sizeof(int));
                pthread_mutex_lock(&mutex_envio_scheduler);
                empaquetar(mensaje, cliente_fd, OPKM_RESPUESTA_INIT);
                pthread_mutex_unlock(&mutex_envio_scheduler);
                break;
            }

            case OPKM_FIN_PROC: {
                uint32_t pid;
                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                
                finalizar_proceso(pid);
                break;
            }

            case OPKM_CREAR_SEGMENTO: {
                uint32_t pid;
                int id_segmento, tamanio;
                
                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &id_segmento, sizeof(int));
                leer_de_buffer(paquete->buffer, &tamanio, sizeof(int));

                int res = crear_segmento(pid, id_segmento, tamanio);
                int respuesta_alloc = 0; 
                
                if (res == 0) {
                    respuesta_alloc = 1;        // creado
                } else if (res == -2) {
                    respuesta_alloc = 2;        // sin lugar libre ahora (espera)
                } else if (res == -3) {
                    respuesta_alloc = 3;        // excede la memoria total (espera un stick nuevo)
                }

                t_buffer* mensaje = crear_buffer(sizeof(int));
                agregar_a_buffer(mensaje, &respuesta_alloc, sizeof(int));
                pthread_mutex_lock(&mutex_envio_scheduler);
                empaquetar(mensaje, cliente_fd, OPKM_RESPUESTA_ALLOC);
                pthread_mutex_unlock(&mutex_envio_scheduler);
                break;
            }

            case OPKM_ELIMINAR_SEGMENTO: {
                uint32_t pid;
                int id_segmento;

                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &id_segmento, sizeof(int));

                int res = liberar_segmento(pid, id_segmento);
                int respuesta_alloc = (res == 0) ? 1 : 0;

                t_buffer* mensaje = crear_buffer(sizeof(int));
                agregar_a_buffer(mensaje, &respuesta_alloc, sizeof(int));
                pthread_mutex_lock(&mutex_envio_scheduler);
                empaquetar(mensaje, cliente_fd, OPKM_RESPUESTA_ALLOC);
                pthread_mutex_unlock(&mutex_envio_scheduler);
                break;
            }

            case OPKM_WRITE: {
                uint32_t pid;
                uint32_t dir_logica;
                int tamanio;

                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &dir_logica, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &tamanio, sizeof(int));

                void* datos = malloc(tamanio);
                leer_de_buffer(paquete->buffer, datos, tamanio);

                pthread_mutex_lock(&mutex_tabla_procesos);
                if (escritura_logica(pid, dir_logica, tamanio, datos) < 0) {
                    log_error(logger, "## PID: %u - No se pudo escribir en la direccion logica %u", pid, dir_logica);
                }
                pthread_mutex_unlock(&mutex_tabla_procesos);
                free(datos);

                t_buffer* mensaje = crear_buffer(sizeof(uint32_t));
                agregar_a_buffer(mensaje, &pid, sizeof(uint32_t));
                pthread_mutex_lock(&mutex_envio_scheduler);
                empaquetar(mensaje, cliente_fd, OPKM_RESPUESTA_WRITE_OK);
                pthread_mutex_unlock(&mutex_envio_scheduler);
                break;
            }

            case OPKM_LECTURA_STDOUT: {
                uint32_t pid;
                uint32_t dir_logica;
                int tamanio;

                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &dir_logica, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &tamanio, sizeof(int));

                /* Mismo criterio que en OPKM_WRITE: se traduce al momento del
                 * acceso, con la tabla de segmentos vigente. */
                void* datos_leidos = malloc(tamanio);
                pthread_mutex_lock(&mutex_tabla_procesos);
                if (lectura_logica(pid, dir_logica, tamanio, datos_leidos) < 0) {
                    log_error(logger, "## PID: %u - No se pudo leer la direccion logica %u", pid, dir_logica);
                    memset(datos_leidos, 0, tamanio);
                }
                pthread_mutex_unlock(&mutex_tabla_procesos);

                t_buffer* mensaje = crear_buffer(sizeof(uint32_t) + sizeof(int) + tamanio);
                agregar_a_buffer(mensaje, &pid, sizeof(uint32_t));
                agregar_a_buffer(mensaje, &tamanio, sizeof(int));
                agregar_a_buffer(mensaje, datos_leidos, tamanio);

                pthread_mutex_lock(&mutex_envio_scheduler);
                empaquetar(mensaje, cliente_fd, OPKM_RESPUESTA_LECTURA_STDOUT);
                pthread_mutex_unlock(&mutex_envio_scheduler);
                free(datos_leidos);
                break;
            }

            case OPKM_SUSPEND_PROC: {
                uint32_t pid;
                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                
                suspender_proceso(pid);
                break;
            }

            case OPKM_CHECK_ESPACIO_LIBRE: {
                uint32_t pid;
                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                
                int res = dessuspender_proceso(pid);
                int respuesta_espacio = (res == 0) ? OPKM_ESPACIO_DISPONIBLE : -1;

                t_buffer* mensaje = crear_buffer(sizeof(int));
                agregar_a_buffer(mensaje, &respuesta_espacio, sizeof(int));
                pthread_mutex_lock(&mutex_envio_scheduler);
                empaquetar(mensaje, cliente_fd, OPKM_RESPUESTA_ESPACIO);
                pthread_mutex_unlock(&mutex_envio_scheduler);
                break;
            }

            default: {
                log_error(logger, "Operacion desconocida en KScheduler: %d", paquete->codigo_operacion);
                break;
            }
        }
        eliminar_paquete(paquete);
}

static void* worker_peticiones_scheduler(void* arg){
    int cliente_fd = *(int*) arg;
    free(arg);

    while (1) {
        sem_wait(&sem_peticiones_scheduler);

        pthread_mutex_lock(&mutex_cola_peticiones_scheduler);
        t_paquete* paquete = queue_is_empty(cola_peticiones_scheduler)
                           ? NULL
                           : queue_pop(cola_peticiones_scheduler);
        pthread_mutex_unlock(&mutex_cola_peticiones_scheduler);

        if (paquete == NULL) {
            if (scheduler_desconectado) break;
            continue;
        }

        procesar_peticion_scheduler(cliente_fd, paquete);
    }

    return NULL;
}

int manejoKScheduler(int cliente_fd){
    scheduler_desconectado = false;
    cola_peticiones_scheduler = queue_create();
    pthread_mutex_init(&mutex_cola_peticiones_scheduler, NULL);
    sem_init(&sem_peticiones_scheduler, 0, 0);
    sem_init(&sem_compactacion_ok, 0, 0);

    int* fd_worker = malloc(sizeof(int));
    *fd_worker = cliente_fd;

    pthread_t hilo_worker;
    pthread_create(&hilo_worker, NULL, worker_peticiones_scheduler, fd_worker);
    pthread_detach(hilo_worker);

    while (1) {
        t_paquete* paquete = recibir_paquete(cliente_fd);

        if (paquete == NULL) {
            scheduler_desconectado = true;
            sem_post(&sem_compactacion_ok);      // destraba una compactacion en curso
            sem_post(&sem_peticiones_scheduler); // destraba al worker
            close(cliente_fd);
            return -1;
        }

        if (paquete->codigo_operacion == OPKM_COMPACTAR_OK) {
            eliminar_paquete(paquete);
            sem_post(&sem_compactacion_ok);
            continue;
        }

        pthread_mutex_lock(&mutex_cola_peticiones_scheduler);
        queue_push(cola_peticiones_scheduler, paquete);
        pthread_mutex_unlock(&mutex_cola_peticiones_scheduler);
        sem_post(&sem_peticiones_scheduler);
    }

    return 0;
}

int manejoMStick(int cliente_fd, uint32_t tamanio_stick){
    t_memory_stick* stick = malloc(sizeof(t_memory_stick));
    stick->fd = cliente_fd;
    stick->tamanio = tamanio_stick;
    
    pthread_mutex_init(&stick->mutex_operacion, NULL);
    sem_init(&stick->sem_respuesta, 0, 0);
    stick->buffer_respuesta = NULL;
    stick->conectado = true;

    pthread_mutex_lock(&mutex_lista_sticks);
    
    uint32_t base_asignada = 0;
    int cantidad_sticks = list_size(lista_memory_sticks);
    
    if (cantidad_sticks > 0) {
        t_memory_stick* ultimo_stick = list_get(lista_memory_sticks, cantidad_sticks - 1);
        base_asignada = ultimo_stick->base_global + ultimo_stick->tamanio;
    }
    
    stick->base_global = base_asignada;
    list_add(lista_memory_sticks, stick);
    
    pthread_mutex_unlock(&mutex_lista_sticks);

    notificar_stick_KScheduler(tamanio_stick);

    while(1){
        t_paquete* paquete = recibir_paquete(cliente_fd);
        
        if(paquete == NULL){
            log_error(logger, "Se perdió la conexión con el Memory Stick (FD: %d).", cliente_fd);

            pthread_mutex_lock(&mutex_lista_sticks);
            stick->conectado = false;
            pthread_mutex_unlock(&mutex_lista_sticks);

            stick->buffer_respuesta = NULL;
            sem_post(&stick->sem_respuesta);

            notificar_memoria_corrupta();
            finalizar_por_bsod();
            break;
        }

        switch(paquete->codigo_operacion){
            case OPCPU_WRITE:
                sem_post(&stick->sem_respuesta);
                break;

            case OPCPU_READ:
                stick->buffer_respuesta = malloc(paquete->buffer->size);
                memcpy(stick->buffer_respuesta, paquete->buffer->stream, paquete->buffer->size);
                sem_post(&stick->sem_respuesta);
                break;

            default:
                log_warning(logger, "Operación desconocida desde Memory Stick: %d", paquete->codigo_operacion);
                break;
        }
        
        eliminar_paquete(paquete);
    }

    close(cliente_fd);
    return -1;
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
                empaquetar(msg, cliente_fd, OP_MEMORY_READ_OK);
                break;
            }
            case OP_MEMORY_WRITE: {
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
                empaquetar(msg, cliente_fd, OP_MEMORY_WRITE_OK);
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
                    uint32_t len = 0;
                    t_buffer* msg = crear_buffer(sizeof(uint32_t));
                    agregar_a_buffer(msg, &len, sizeof(uint32_t));
                    empaquetar(msg, cliente_fd, OP_INSTRUCCION_OK); 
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
            case OP_GET_SEGMENT_SIZE: {
                uint32_t seg_max = (uint32_t) config_get_long_value(config,"SEGMENT_MAX_SIZE");
                t_buffer* buffer = crear_buffer(sizeof(seg_max));
                agregar_a_buffer(buffer, &seg_max, sizeof(uint32_t));
                empaquetar(buffer, cliente_fd, OP_SEGMENT_SIZE_RESPONSE);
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


void notificar_stick_KScheduler(uint32_t tamanio_stick){
    if (fd_KScheduler < 0){
        log_error(logger, "Error: No pudo notificarse al scheduler");
        return;
    } 
    int espacio = espacioLibre();
    t_buffer* buffer = crear_buffer(sizeof(int));
    agregar_a_buffer(buffer, &espacio, sizeof(int));
    
    pthread_mutex_lock(&mutex_envio_scheduler);
    empaquetar(buffer, fd_KScheduler, OPKM_NUEVO_STICK);
    pthread_mutex_unlock(&mutex_envio_scheduler);
}

void notificar_memoria_corrupta(void) {
    if (fd_KScheduler < 0){
        log_error(logger, "Error: No pudo notificarse al scheduler");
        return;
    } 
    t_buffer* buffer = crear_buffer(0);
    
    pthread_mutex_lock(&mutex_envio_scheduler);
    empaquetar(buffer, fd_KScheduler, OPKM_MEM_CORRUPTA);
    pthread_mutex_unlock(&mutex_envio_scheduler);
    
    log_error(logger, "## Memory Stick desconectado - Memoria corrupta");
}

int solicitar_compactacion_KScheduler(void) {
    if (fd_KScheduler < 0) {
        log_error(logger, "Error: sin conexion con el Scheduler para compactar");
        return -1;
    }

    t_buffer* buf = crear_buffer(0);

    pthread_mutex_lock(&mutex_envio_scheduler);
    empaquetar(buf, fd_KScheduler, OPKM_COMPACTAR);
    pthread_mutex_unlock(&mutex_envio_scheduler);

    sem_wait(&sem_compactacion_ok);

    return scheduler_desconectado ? -1 : 0;
}

int notificar_fin_compactacion_KScheduler(void) {
    if (fd_KScheduler < 0) return -1;
    t_buffer* buf = crear_buffer(0);
    
    pthread_mutex_lock(&mutex_envio_scheduler);
    empaquetar(buf, fd_KScheduler, OPKM_FIN_COMPACTACION);
    pthread_mutex_unlock(&mutex_envio_scheduler);
    
    return 0;
}