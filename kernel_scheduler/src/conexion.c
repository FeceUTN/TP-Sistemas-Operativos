#include"headers/conexion.h"
int crear_server(){
    long puerto = config_get_long_value(config, "PUERTO_ESCUCHA");

    server_fd = iniciar_servidor(puerto);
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
    t_buffer* buf = crear_buffer(0);
    empaquetar(buf, socket, KSCHEDULER);
    log_info(logger, "## Conectado a Kernel Memory");
    return socket;
}

void* atender_cliente(void* arg){
    int socket_cliente = *(int*) arg;
    free(arg);
    uint32_t cpu_id = 0;

    t_paquete* paquete = recibir_paquete(socket_cliente);
    
    if(paquete == NULL){
        log_error(logger, "Error: paquete vacio o corrupto");
        close(socket_cliente);
        return NULL;
    }

    switch(paquete->codigo_operacion){
        case HSK_CPU:
            leer_de_buffer(paquete->buffer, &cpu_id, sizeof(uint32_t));
            log_info(logger, "## CPU %u Conectada", cpu_id);
            eliminar_paquete(paquete);
            manejar_conexion_cpu(socket_cliente, cpu_id);
            break;
            
        case HSK_CPU_INTERRUPT:
            leer_de_buffer(paquete->buffer, &cpu_id, sizeof(uint32_t));
            log_info(logger, "## CPU %u Conectada (Puerto Interrupt)", cpu_id);
            eliminar_paquete(paquete);
            manejar_conexion_cpu_interrupt(socket_cliente, cpu_id);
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

void manejar_conexion_cpu(int socket_cliente, int cpu_id){

    t_cpu* nueva_cpu = malloc(sizeof(t_cpu));
    nueva_cpu->cpu_id = cpu_id;                             
    nueva_cpu->socket = socket_cliente;        
    nueva_cpu->socket_interrupt = -1;                   
    nueva_cpu->ocupada = false;
    nueva_cpu->pcb_actual = NULL;

    pthread_mutex_lock(&mutex_lista_cpus);
    list_add(lista_cpus, nueva_cpu);
    pthread_mutex_unlock(&mutex_lista_cpus);

    sem_post(&cpus_libres);

    int activo=1;
    while(activo){
        t_paquete* paquete = recibir_paquete(socket_cliente);

        if(paquete==NULL){
            log_error(logger, "Error: paquete vacio o corrupto");
            close(socket_cliente);
            return;
            break;
        }

        switch(paquete->codigo_operacion){ //desempaquetar
            case SYSCALL_INIT_PROC:{
                t_paquete_proceso* paquete_proc = desempaquetar_proceso(paquete);
                gestionar_creacion_proceso(paquete_proc->path, paquete_proc->prioridad);
                free(paquete_proc);
                break;
            }

            case MOTIVO_FIN_QUANTUM:{
                t_cpu* cpu=obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;
                if(pcb!=NULL){
                    pcb->estado = READY;
                    log_info(logger, "## (%d) Pasa del estado EXEC al estado READY", pcb->PID);
                    log_info(logger, "## (%d) Desalojado por fin de quantum", pcb->PID);
                    pthread_mutex_lock(&mutex_cola_ready);
                    if (nivel_cmn > 0) {
                        queue_push(colas_multinivel[pcb->prioridad], pcb);
                    } else {
                        queue_push(cola_ready, pcb);
                    }
                    pthread_mutex_unlock(&mutex_cola_ready);
                    sem_post(&sem_procesos_en_ready);

                    cpu->pcb_actual = NULL;
                    cpu->ocupada = false;
                    sem_post(&cpus_libres);
                }else{
                    //error
                }
                break;
            }

            case MOTIVO_EXIT:{
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;

                if(pcb == NULL){
                    log_error(logger, "## MOTIVO_EXIT recibido sin proceso asociado a la CPU");
                    break;
                }

                pcb->estado = EXIT;
                log_info(logger, "## (%d) finalizó su ejecución con motivo de SUCCESS", pcb->PID);

                mandar_mensaje_liberar_memoria(pcb->PID);

                pthread_mutex_lock(&mutex_lista_procesos_global);
                list_remove_element(lista_procesos_global, pcb);
                pthread_mutex_unlock(&mutex_lista_procesos_global);

                if(pcb->path) free(pcb->path);
                free(pcb);
                cpu->pcb_actual = NULL;
                cpu->ocupada = false;
                sem_post(&cpus_libres);
                break;
            }


            case MOTIVO_SEG_FAULT:{
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;

                if(pcb == NULL){
                    break;
                }

                pcb->estado = EXIT;
                log_info(logger, "## (%d) finalizó su ejecución con motivo de SEG_FAULT", pcb->PID);

                mandar_mensaje_liberar_memoria(pcb->PID);

                pthread_mutex_lock(&mutex_lista_procesos_global);
                list_remove_element(lista_procesos_global, pcb);
                pthread_mutex_unlock(&mutex_lista_procesos_global);

                if(pcb->path) free(pcb->path);
                free(pcb);
                cpu->pcb_actual = NULL;
                cpu->ocupada = false;
                sem_post(&cpus_libres);
                break;
            }

            case SYSCALL_SLEEP: {
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;
                log_info(logger, "## (%d) - Solicitó syscall: SLEEP", pcb->PID);

                buffer_leer_uint8(paquete->buffer);
                char* str_tiempo = buffer_leer_string(paquete->buffer);
                int unidades_trabajo = atoi(str_tiempo);
                free(str_tiempo);

                pcb->estado = BLOCKED;
                pthread_mutex_lock(&mutex_lista_blocked);
                list_add(lista_blocked, pcb);
                pthread_mutex_unlock(&mutex_lista_blocked);
                log_info(logger, "## (%d) Pasa del estado EXEC al estado BLOCKED", pcb->PID);

                t_io* modulo_io = buscar_struct_io("SLEEP");

                if (modulo_io != NULL) {
                    if (modulo_io->ocupada) {
                        t_peticion_io* peticion = malloc(sizeof(t_peticion_io));
                        peticion->pcb = pcb;
                        peticion->tipo = PETICION_IO_GENERICA;
                        peticion->unidades_de_trabajo = unidades_trabajo;
                        queue_push(modulo_io->cola_peticiones, peticion);
                    } else {
                        modulo_io->ocupada = true;
                        enviar_pid_y_parametro(modulo_io->socket, OPIO_EXECUTE_PROC, pcb->PID, unidades_trabajo);
                    }

                    cpu->pcb_actual = NULL;
                    cpu->ocupada = false;
                    sem_post(&cpus_libres);

                    pthread_t hilo_timer;
                    uint32_t* pid_arg = malloc(sizeof(uint32_t));
                    *pid_arg = pcb->PID;
                    pthread_create(&hilo_timer, NULL, controlar_suspension, pid_arg);
                    pthread_detach(hilo_timer);

                } else {
                    log_error(logger, "## No hay módulo SLEEP conectado - Finalizando (%d)", pcb->PID);
                    pthread_mutex_lock(&mutex_lista_blocked);
                    list_remove_element(lista_blocked, pcb);
                    pthread_mutex_unlock(&mutex_lista_blocked);

                    pcb->estado = EXIT;
                    log_info(logger, "## (%d) finalizó su ejecución con motivo de SEG_FAULT", pcb->PID);
                    mandar_mensaje_liberar_memoria(pcb->PID);
                    if (pcb->path) free(pcb->path);
                    free(pcb);

                    cpu->pcb_actual = NULL;
                    cpu->ocupada = false;
                    sem_post(&cpus_libres);
                }
                break;
            }

            case SYSCALL_MUTEX_CREATE: {
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;
                log_info(logger, "## (%d) - Solicitó syscall: MUTEX_CREATE", pcb->PID);

                buffer_leer_uint8(paquete->buffer);
                char* nombre_recurso = buffer_leer_string(paquete->buffer);

                pthread_mutex_lock(&mutex_lista_recursos);
                t_recurso* recurso = buscar_recurso(nombre_recurso);

                if (recurso == NULL) {
                    t_recurso* nuevo_recurso = malloc(sizeof(t_recurso));
                    nuevo_recurso->nombre = string_duplicate(nombre_recurso);
                    nuevo_recurso->instancias = 1;
                    nuevo_recurso->cola_bloqueados = queue_create();
                    nuevo_recurso->duenio = NULL;

                    list_add(lista_recursos, nuevo_recurso);
                }
                pthread_mutex_unlock(&mutex_lista_recursos);

                free(nombre_recurso);
                mandar_proc_a_cpu(pcb, cpu);
                break;
            }

            case SYSCALL_MUTEX_LOCK:{
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;
                log_info(logger, "## (%d) - Solicitó syscall: MUTEX_LOCK", pcb->PID);

                buffer_leer_uint8(paquete->buffer);
                char* nombre_recurso = buffer_leer_string(paquete->buffer);

                pthread_mutex_lock(&mutex_lista_recursos);
                t_recurso* recurso = buscar_recurso(nombre_recurso);

                if(recurso != NULL){
                    recurso->instancias--;

                    if(recurso->instancias < 0){
                        pcb->estado = BLOCKED;
                        log_info(logger, "## (%d) Pasa del estado EXEC al estado BLOCKED", pcb->PID);
                        queue_push(recurso->cola_bloqueados, pcb);
                        aplicar_herencia_prioridad(recurso, pcb);
                        pthread_mutex_unlock(&mutex_lista_recursos);

                        cpu->pcb_actual = NULL;
                        cpu->ocupada = false;
                        sem_post(&cpus_libres);

                    } else {
                        recurso->duenio = pcb;
                        log_info(logger, "## (%d) Toma el Mutex %s", pcb->PID, nombre_recurso);
                        pthread_mutex_unlock(&mutex_lista_recursos);
                        mandar_proc_a_cpu(pcb, cpu);
                    }
                } else {
                    pthread_mutex_unlock(&mutex_lista_recursos);
                    //log error
                }
                free(nombre_recurso);
                break;
            }

            case SYSCALL_MUTEX_UNLOCK:{
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;
                log_info(logger, "## (%d) - Solicitó syscall: MUTEX_UNLOCK", pcb->PID);

                buffer_leer_uint8(paquete->buffer);
                char* nombre_recurso = buffer_leer_string(paquete->buffer);

                log_info(logger, "## (%d) Libera el Mutex %s", pcb->PID, nombre_recurso);

                pthread_mutex_lock(&mutex_lista_recursos);
                t_recurso* recurso = buscar_recurso(nombre_recurso);

                if(recurso != NULL){
                    restaurar_prioridad(pcb);
                    recurso->instancias++;

                    if(recurso->instancias <= 0){
                        t_pcb* pcb_desb = queue_pop(recurso->cola_bloqueados);

                        if(pcb_desb != NULL){
                            pcb_desb->estado = READY;
                            log_info(logger, "## (%d) Pasa del estado BLOCKED al estado READY", pcb_desb->PID);
                            recurso->duenio = pcb_desb;

                            pthread_mutex_lock(&mutex_cola_ready);
                            if (nivel_cmn > 0) {
                                queue_push(colas_multinivel[pcb_desb->prioridad], pcb_desb);
                            } else {
                                queue_push(cola_ready, pcb_desb);
                            }
                            pthread_mutex_unlock(&mutex_cola_ready);
                            sem_post(&sem_procesos_en_ready);
                        }
                    }
                    pthread_mutex_unlock(&mutex_lista_recursos);
                    mandar_proc_a_cpu(pcb, cpu);

                } else {
                    pthread_mutex_unlock(&mutex_lista_recursos);
                    //error
                }
                free(nombre_recurso);
                break;
            }

            case MOTIVO_COMPACTACION:{
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;
                if(pcb != NULL) {
                    pcb->estado = READY;
                    log_info(logger, "## (%d) Pasa del estado EXEC al estado READY", pcb->PID);

                    pthread_mutex_lock(&mutex_cola_ready);
                    if (nivel_cmn > 0){
                        list_add_in_index(colas_multinivel[pcb->prioridad]->elements, 0, pcb);
                    }else{
                        list_add_in_index(cola_ready->elements, 0, pcb);
                    }
                    pthread_mutex_unlock(&mutex_cola_ready);
                    
                    cpu->pcb_actual = NULL;
                    cpu->ocupada = false;
                    sem_post(&sem_desalojo_cpus); 
                }
                break;
            }
            case SYSCALL_MEM_ALLOC:{
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;
                log_info(logger, "## (%d) - Solicitó syscall: MEM_ALLOC", pcb->PID);

                buffer_leer_uint8(paquete->buffer);
                char* str_id = buffer_leer_string(paquete->buffer);
                char* str_tam = buffer_leer_string(paquete->buffer);
                int id_segmento = atoi(str_id);
                int tamanio = atoi(str_tam);
                free(str_id);
                free(str_tam);
            
                pthread_mutex_lock(&mutex_mem_alloc_km);
                solicitar_creacion_segmento(pcb->PID, id_segmento, tamanio);
                pthread_mutex_unlock(&mutex_mem_alloc_km);
                sem_wait(&sem_respuesta_alloc);
                int resultado = respuesta_alloc;
                        
                if(resultado == 1){
                    mandar_proc_a_cpu(pcb, cpu);
                    
                }else if(resultado == 2){ 
                    //COmpactacion
                    iniciar_desalojo_por_compactacion(cpu);

                    int cpus_a_esperar = 0;
                    pthread_mutex_lock(&mutex_lista_cpus);
                    for(int i = 0; i < list_size(lista_cpus); i++) {
                        t_cpu* aux = list_get(lista_cpus, i);
                        if(aux->ocupada && aux->socket != cpu->socket) cpus_a_esperar++;
                    }
                    pthread_mutex_unlock(&mutex_lista_cpus);

                    for(int i = 0; i < cpus_a_esperar; i++) sem_wait(&sem_desalojo_cpus);

                    t_buffer* buffer_compactar = malloc(sizeof(t_buffer));
                    buffer_compactar->size = 0; 
                    buffer_compactar->stream = NULL;
                    empaquetar(buffer_compactar, socket_conexion, 207);

                    sem_wait(&sem_fin_compactacion);
                    pthread_mutex_unlock(&mutex_planificacion_frenada);
                    
                    mandar_proc_a_cpu(pcb, cpu); 
                    
                }else{
                    log_error(logger, "Out of Memory para el proceso %d", pcb->PID);
                }
                break;
            }

            case SYSCALL_STDIN: {
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;
                log_info(logger, "## (%d) - Solicitó syscall: STDIN", pcb->PID);

                buffer_leer_uint8(paquete->buffer);
                char* str_dir = buffer_leer_string(paquete->buffer);
                char* str_tam = buffer_leer_string(paquete->buffer);
                uint32_t dir_fisica = (uint32_t)strtoul(str_dir, NULL, 10);
                int tamanio = atoi(str_tam);
                free(str_dir);
                free(str_tam);

                pcb->estado = BLOCKED;
                pthread_mutex_lock(&mutex_lista_blocked);
                list_add(lista_blocked, pcb);
                pthread_mutex_unlock(&mutex_lista_blocked);
                log_info(logger, "## (%d) Pasa del estado EXEC al estado BLOCKED", pcb->PID);

                t_io* modulo_io = buscar_struct_io("STDIN");
                if (modulo_io != NULL) {
                    t_peticion_io* peticion = malloc(sizeof(t_peticion_io));
                    peticion->pcb = pcb;
                    peticion->tipo = PETICION_IO_STDIN;
                    peticion->direccion_fisica = dir_fisica;
                    peticion->tamanio = tamanio;

                    if (modulo_io->ocupada) {
                        queue_push(modulo_io->cola_peticiones, peticion);
                    } else {
                        modulo_io->ocupada = true;
                        modulo_io->peticion_actual = peticion;
                        enviar_pid_y_parametro(modulo_io->socket, OP_IO_STDIN, pcb->PID, tamanio);
                    }
                    cpu->pcb_actual = NULL;
                    cpu->ocupada = false;
                    sem_post(&cpus_libres);

                } else {
                    log_error(logger, "## No hay módulo STDIN conectado - Finalizando (%d)", pcb->PID);
                    pthread_mutex_lock(&mutex_lista_blocked);
                    list_remove_element(lista_blocked, pcb);
                    pthread_mutex_unlock(&mutex_lista_blocked);

                    pcb->estado = EXIT;
                    log_info(logger, "## (%d) finalizó su ejecución con motivo de SEG_FAULT", pcb->PID);
                    mandar_mensaje_liberar_memoria(pcb->PID);
                    if (pcb->path) free(pcb->path);
                    free(pcb);

                    cpu->pcb_actual = NULL;
                    cpu->ocupada = false;
                    sem_post(&cpus_libres);
                }
                break;
            }

            case SYSCALL_STDOUT:{
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;
                log_info(logger, "## (%d) - Solicitó syscall: STDOUT", pcb->PID);

                buffer_leer_uint8(paquete->buffer);
                char* str_dir = buffer_leer_string(paquete->buffer);
                char* str_tam = buffer_leer_string(paquete->buffer);
                uint32_t dir_fisica = (uint32_t)strtoul(str_dir, NULL, 10);
                int tamanio = atoi(str_tam);
                free(str_dir);
                free(str_tam);

                pcb->estado = BLOCKED;
                pthread_mutex_lock(&mutex_lista_blocked);
                list_add(lista_blocked, pcb);
                pthread_mutex_unlock(&mutex_lista_blocked);
                log_info(logger, "## (%d) Pasa del estado EXEC al estado BLOCKED", pcb->PID);

                t_io* modulo_io = buscar_struct_io("STDOUT");
                if (modulo_io != NULL) {
                    t_peticion_io* peticion = malloc(sizeof(t_peticion_io));
                    peticion->pcb = pcb;
                    peticion->tipo = PETICION_IO_STDOUT;
                    peticion->direccion_fisica = dir_fisica;
                    peticion->tamanio = tamanio;

                    if (modulo_io->ocupada) {
                        queue_push(modulo_io->cola_peticiones, peticion);
                    } else {
                        modulo_io->ocupada = true;
                        modulo_io->peticion_actual = peticion;
                        solicitar_lectura_memoria(pcb->PID, dir_fisica, tamanio, OPKM_LECTURA_STDOUT);
                    }
                    cpu->pcb_actual = NULL;
                    cpu->ocupada = false;
                    sem_post(&cpus_libres);

                } else {
                    log_error(logger, "## No hay módulo STDOUT conectado - Finalizando (%d)", pcb->PID);
                    pthread_mutex_lock(&mutex_lista_blocked);
                    list_remove_element(lista_blocked, pcb);
                    pthread_mutex_unlock(&mutex_lista_blocked);

                    pcb->estado = EXIT;
                    log_info(logger, "## (%d) finalizó su ejecución con motivo de SEG_FAULT", pcb->PID);
                    mandar_mensaje_liberar_memoria(pcb->PID);
                    if (pcb->path) free(pcb->path);
                    free(pcb);

                    cpu->pcb_actual = NULL;
                    cpu->ocupada = false;
                    sem_post(&cpus_libres);
                }
                break;
            }
        }
            eliminar_paquete(paquete);
    }
    close(socket_cliente);
}

void manejar_conexion_cpu_interrupt(int socket_cliente, int cpu_id){    

    log_info(logger, "## CPU %d Conectada (Puerto Interrupt)", cpu_id);

    pthread_mutex_lock(&mutex_lista_cpus);
    t_cpu* cpu_existente = NULL;
    for(int i = 0; i < list_size(lista_cpus); i++){
        t_cpu* aux = list_get(lista_cpus, i);
        if(aux->cpu_id == cpu_id){
            cpu_existente = aux;
            break;
        }
    }

    if(cpu_existente != NULL){
        cpu_existente->socket_interrupt = socket_cliente;
    } else {
        log_error(logger, "Llegó un Interrupt para la CPU %d pero no existe su Dispatch", cpu_id);
        close(socket_cliente);
    }
    pthread_mutex_unlock(&mutex_lista_cpus);
}


void manejar_conexion_io(int socket_cliente){
    int tamaño_nombre;
    recv(socket_cliente, &tamaño_nombre, sizeof(int), MSG_WAITALL);

    char* nombre_io = malloc(tamaño_nombre);
    recv(socket_cliente, nombre_io, tamaño_nombre, MSG_WAITALL);

    t_io* modulo_io = malloc(sizeof(t_io));
    modulo_io->nombre = string_duplicate(nombre_io);
    modulo_io->socket = socket_cliente;
    modulo_io->ocupada = false;
    modulo_io->cola_peticiones = queue_create();
    modulo_io->peticion_actual=NULL;
    pthread_mutex_lock(&mutex_lista_ios);
    list_add(lista_ios, modulo_io);
    pthread_mutex_unlock(&mutex_lista_ios);

    free(nombre_io);

    int activo = 1;
    while(activo){
        t_paquete* paquete = recibir_paquete(socket_cliente);
        if(paquete == NULL){
            break;
        }

        switch(paquete->codigo_operacion){
            case OPIO_FIN_PROC: {
                uint32_t pid_desbl;
                memcpy(&pid_desbl, paquete->buffer->stream, sizeof(uint32_t));
                
                t_pcb* pcb = buscar_pcb_global(pid_desbl);

                if(pcb != NULL){
                    pcb->estado = READY;
                    pthread_mutex_lock(&mutex_cola_ready);
                    queue_push(cola_ready, pcb);
                    pthread_mutex_unlock(&mutex_cola_ready);
                    sem_post(&sem_procesos_en_ready);
                }
                
                t_io* io_actual = buscar_io_por_socket(socket_cliente);
                desencolar_siguiente_peticion(io_actual);
                break;
            }
            case OP_IO_FIN_STDIN: {
                uint32_t pid_desbl;
                int offset = 0;
                memcpy(&pid_desbl, paquete->buffer->stream + offset, sizeof(uint32_t));
                offset += sizeof(uint32_t);

                int tamanio;
                memcpy(&tamanio, paquete->buffer->stream + offset, sizeof(int));
                offset += sizeof(int);

                void* buffer_teclado = malloc(tamanio);
                memcpy(buffer_teclado, paquete->buffer->stream + offset, tamanio);

                
                t_io* io_actual = buscar_io_por_socket(socket_cliente);

                if(io_actual != NULL && io_actual->peticion_actual != NULL){
                    solicitar_escritura_memoria(pid_desbl, io_actual->peticion_actual->direccion_fisica, tamanio, buffer_teclado);
                    free(io_actual->peticion_actual);
                    io_actual->peticion_actual = NULL;
                }

                free(buffer_teclado);
                desencolar_siguiente_peticion(io_actual);
                break;
            }
            case OP_IO_FIN_STDOUT:{
                uint32_t pid_desbl;
                memcpy(&pid_desbl, paquete->buffer->stream, sizeof(uint32_t));
                finalizar_operacion_io_y_ready(pid_desbl);
                t_io* io_actual = buscar_io_por_socket(socket_cliente);
                desencolar_siguiente_peticion(io_actual);
                break;
            }
        }
        eliminar_paquete(paquete);
    }
    close(socket_cliente);
}

void* escuchar_kernel_memory(void* arg){
    int socket_memoria = *(int*)arg;

    log_info(logger, "Hilo escuchador de Kernel Memory iniciado.");

    while (1){
        t_paquete* paquete = recibir_paquete(socket_memoria);

        if (paquete == NULL){
            log_error(logger, "Se perdió la conexión con Kernel Memory.");
            disparar_bsod();
            return NULL;
        }

        switch (paquete->codigo_operacion){
            case OPKM_FIN_COMPACTACION:
                log_info(logger, "## Fin de compactación");
                sem_post(&sem_fin_compactacion); 
                sem_post(&sem_eventos_memoria);
                break;
            case OPKM_NUEVO_STICK:
                sem_post(&sem_eventos_memoria); 
                break;
            case OPKM_RESPUESTA_ESPACIO:
                leer_de_buffer(paquete->buffer, &respuesta_espacio_global, sizeof(int));
                sem_post(&sem_respuesta_espacio); 
                break;
            case OPKM_RESPUESTA_ALLOC:
                leer_de_buffer(paquete->buffer, &respuesta_alloc, sizeof(int));
                sem_post(&sem_respuesta_alloc);
                break;
            case OPKM_RESPUESTA_INIT:
                leer_de_buffer(paquete->buffer, &respuesta_init_proc, sizeof(int));
                sem_post(&sem_respuesta_init_proc);
                break;
            case OPKM_RESPUESTA_LECTURA_STDOUT:{
                uint32_t pid;
                int tamanio;
                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &tamanio, sizeof(int));
                
                void* datos_leidos = malloc(tamanio);
                leer_de_buffer(paquete->buffer, datos_leidos, tamanio);

                t_io* modulo_io = buscar_io_activa_por_pid(pid); 
                if(modulo_io != NULL){
                    t_buffer* buffer_io = crear_buffer(sizeof(uint32_t) + sizeof(int) + tamanio);

                    agregar_a_buffer(buffer_io, &pid, sizeof(uint32_t));
                    agregar_a_buffer(buffer_io, &tamanio, sizeof(int));
                    agregar_a_buffer(buffer_io, datos_leidos, tamanio);

                    empaquetar(buffer_io, modulo_io->socket, OP_IO_STDOUT_WRITE);
                }
                free(datos_leidos);
                break;
            }
            case OPKM_RESPUESTA_WRITE_OK:{
                uint32_t pid;
                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                finalizar_operacion_io_y_ready(pid);
                break;
            }
            default:
                log_warning(logger, "Operación de Memoria recibida: %d", paquete->codigo_operacion);
                break;
        }
        eliminar_paquete(paquete);
    }
    return NULL;
}

void disparar_bsod(){
    log_error(logger, "Se ha gatillado el Blue Screen of Death (BSOD)");

    pthread_mutex_lock(&mutex_planificacion_frenada);
    pthread_mutex_lock(&mutex_lista_procesos_global);
    int cantidad_procesos = list_size(lista_procesos_global);
    
    for (int i = 0; i < cantidad_procesos; i++) {
        t_pcb* pcb = list_get(lista_procesos_global, i);

        log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", pcb->PID);
        
        if (pcb->path) free(pcb->path);
        free(pcb); 
    }
    
    list_destroy(lista_procesos_global);
    pthread_mutex_unlock(&mutex_lista_procesos_global);

    close(server_fd);
    close(socket_conexion); 
    log_error(logger, "## Kernel Scheduler apagado de forma segura por BSOD.");
    exit(EXIT_FAILURE); 
}


//-------------------- AUXILIARES ----------------------

t_pcb* buscar_pcb_global(int pid){
    t_pcb* pcb = NULL;

    pthread_mutex_lock(&mutex_lista_blocked);
    if(lista_blocked != NULL && !list_is_empty(lista_blocked)){
        for(int i=0 ; i < list_size(lista_blocked); i++){
            t_pcb* pcbX = list_get(lista_blocked, i);
            if(pcbX->PID == pid){
                pcb = pcbX;
                list_remove(lista_blocked, i);
                pthread_mutex_unlock(&mutex_lista_blocked);
                return pcb;
            }
        }
    }
    pthread_mutex_unlock(&mutex_lista_blocked);

    pthread_mutex_lock(&mutex_lista_susp_block);
    if(lista_susp_block != NULL && !list_is_empty(lista_susp_block)){
        for(int i=0 ; i < list_size(lista_susp_block); i++){
            t_pcb* pcbX = list_get(lista_susp_block, i);
            if(pcbX->PID == pid){
                pcb = pcbX;
                list_remove(lista_susp_block, i);
                pthread_mutex_unlock(&mutex_lista_susp_block);
                return pcb;
            }
        }
    }
    pthread_mutex_unlock(&mutex_lista_susp_block);

    return pcb;
}


t_recurso* buscar_recurso(char* nombre_recurso){
    t_recurso* recurso = NULL;

    if(lista_recursos !=NULL && !list_is_empty(lista_recursos)){
        for(int i = 0; i<list_size(lista_recursos);i++){
            t_recurso* recursoX = list_get(lista_recursos,i);
            if(strcmp(recursoX->nombre, nombre_recurso) == 0){
                recurso = recursoX;
                break;
            }
        }
    }
    return recurso;
}

t_io* buscar_struct_io(char* nombre_io){
    if(lista_ios == NULL || list_is_empty(lista_ios)) return NULL;
    for(int i = 0; i < list_size(lista_ios); i++){
        t_io* modulo_io = list_get(lista_ios, i);
        if(strcmp(modulo_io->nombre, nombre_io) == 0){
            return modulo_io;
        }
    }
    return NULL;
}

t_io* buscar_io_por_socket(int socket_buscado){
    if(lista_ios == NULL || list_is_empty(lista_ios)) return NULL;
    for(int i = 0; i < list_size(lista_ios); i++){
        t_io* modulo_io = list_get(lista_ios, i);
        if(modulo_io->socket == socket_buscado){
            return modulo_io;
        }
    }
    return NULL;
}

t_cpu* obtener_cpu(int socket_des){
    t_cpu* cpu = NULL;
    for(int i =0;i<list_size(lista_cpus);i++){
        t_cpu* cpuX = list_get(lista_cpus,i);
        if(cpuX->socket == socket_des){ 
            cpu = cpuX;
            break;
        }
    }
    return cpu;
}

int obtener_socket_io(char* nombre_io){
    int socket = -1;
    // ver que no este vacia

    for(int i =0; i < list_size(lista_ios);i++){
        t_io* modulo_io = list_get(lista_ios,i);
        if(strcmp(modulo_io->nombre,nombre_io)==0){
            socket = modulo_io->socket;
            break;
        }
    }
    return socket;
}

void mandar_mensaje_liberar_memoria(uint32_t pid){
    t_buffer* buffer=malloc(sizeof(t_buffer));
    buffer->size=sizeof(uint32_t);
    buffer->stream= malloc(buffer->size);

    memcpy(buffer->stream,&pid,sizeof(uint32_t));
    empaquetar(buffer,socket_conexion,OPKM_FIN_PROC);
}

void aplicar_herencia_prioridad(t_recurso* recurso, t_pcb* pcb_bloqueado){
    t_pcb* pcb_x= recurso->duenio;

    if (pcb_x != NULL && pcb_x->prioridad > pcb_bloqueado->prioridad) {
        int anterior = pcb_x->prioridad;
        pcb_x->prioridad = pcb_bloqueado->prioridad;
        
        log_info(logger, "## %d Cambio de prioridad: %d - %d", pcb_x->PID, anterior, pcb_x->prioridad);
    }
}

void restaurar_prioridad(t_pcb* pcb){
    if (pcb->prioridad != pcb->prioridad_original) {
        int anterior = pcb->prioridad;
        pcb->prioridad = pcb->prioridad_original;
        log_info(logger, "## %d Cambio de prioridad: %d - %d", pcb->PID, anterior, pcb->prioridad);
    }
}

t_io* buscar_io_activa_por_pid(uint32_t pid){
    t_io* encontrado = NULL;
    pthread_mutex_lock(&mutex_lista_ios);
    for (int i = 0; i < list_size(lista_ios); i++) {
        t_io* io = list_get(lista_ios, i);
        if (io->ocupada && io->peticion_actual != NULL && io->peticion_actual->pcb->PID == pid) {
            encontrado = io;
            break;
        }
    }
    pthread_mutex_unlock(&mutex_lista_ios);
    return encontrado;
}

void desencolar_siguiente_peticion(t_io* io_actual){
    if(io_actual != NULL){
        if(!queue_is_empty(io_actual->cola_peticiones)){
            t_peticion_io* sig_peticion = queue_pop(io_actual->cola_peticiones);

            if(sig_peticion->tipo == PETICION_IO_GENERICA){
                enviar_pid_y_parametro(io_actual->socket, OPIO_EXECUTE_PROC, sig_peticion->pcb->PID, sig_peticion->unidades_de_trabajo);
                free(sig_peticion);

            }else if(sig_peticion->tipo == PETICION_IO_STDIN){
                io_actual->peticion_actual = sig_peticion;
                enviar_pid_y_parametro(io_actual->socket, OP_IO_STDIN, sig_peticion->pcb->PID, sig_peticion->tamanio);

            }else if(sig_peticion->tipo == PETICION_IO_STDOUT){
                io_actual->peticion_actual = sig_peticion;
                solicitar_lectura_memoria(sig_peticion->pcb->PID, sig_peticion->direccion_fisica, sig_peticion->tamanio, OPKM_LECTURA_STDOUT);
            }
        }else{
            io_actual->ocupada = false;
        }
    }
}

void solicitar_escritura_memoria(uint32_t pid, uint32_t dir_fisica, int tamanio, void* datos){
    t_buffer* buffer_mem = malloc(sizeof(t_buffer));
    buffer_mem->size = sizeof(uint32_t) * 2 + sizeof(int) + tamanio;
    buffer_mem->stream = malloc(buffer_mem->size);

    int offset = 0;
    memcpy(buffer_mem->stream + offset, &pid, sizeof(uint32_t)); 
    offset += sizeof(uint32_t);
    memcpy(buffer_mem->stream + offset, &dir_fisica, sizeof(uint32_t)); 
    offset += sizeof(uint32_t);
    memcpy(buffer_mem->stream + offset, &tamanio, sizeof(int)); 
    offset += sizeof(int);
    memcpy(buffer_mem->stream + offset, datos, tamanio);

    empaquetar(buffer_mem, socket_conexion, OPKM_WRITE);
}

void solicitar_lectura_memoria(uint32_t pid, uint32_t dir_fisica, int tamanio, int op_code_lectura){
    t_buffer* buffer_mem = malloc(sizeof(t_buffer));
    buffer_mem->size = sizeof(uint32_t) * 2 + sizeof(int);
    buffer_mem->stream = malloc(buffer_mem->size);
    
    int offset = 0;
    memcpy(buffer_mem->stream + offset, &pid, sizeof(uint32_t)); 
    offset += sizeof(uint32_t);
    memcpy(buffer_mem->stream + offset, &dir_fisica, sizeof(uint32_t)); 
    offset += sizeof(uint32_t);
    memcpy(buffer_mem->stream + offset, &tamanio, sizeof(int));
    
    empaquetar(buffer_mem, socket_conexion, op_code_lectura);
}

void enviar_pid_y_parametro(int socket_destino, int op_code, uint32_t pid, int parametro){
    t_buffer* buffer = malloc(sizeof(t_buffer));
    buffer->size = sizeof(uint32_t) + sizeof(int);
    buffer->stream = malloc(buffer->size);

    int offset = 0;
    memcpy(buffer->stream + offset, &pid, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer->stream + offset, &parametro, sizeof(int));

    empaquetar(buffer, socket_destino, op_code);
}

void solicitar_creacion_segmento(uint32_t pid, int id_segmento, int tamanio){
    t_buffer* buffer_km = malloc(sizeof(t_buffer));
    buffer_km->size = sizeof(uint32_t) + sizeof(int) * 2;
    buffer_km->stream = malloc(buffer_km->size);

    int offset = 0;
    memcpy(buffer_km->stream + offset, &pid, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer_km->stream + offset, &id_segmento, sizeof(int));
    offset += sizeof(int);
    memcpy(buffer_km->stream + offset, &tamanio, sizeof(int));

    empaquetar(buffer_km, socket_conexion, OPKM_CREAR_SEGMENTO);
}