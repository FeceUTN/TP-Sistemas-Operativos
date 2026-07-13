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
        t_paquete* paquete = recibir_paquete(socket_cliente);

        if(paquete==NULL){
            //log error
            break;
        }

        switch(paquete->codigo_operacion){ //desempaquetar
            case SYS_INIT_PROC:{
                t_paquete_proceso* paquete_proc = desempaquetar_proceso(paquete);
                gestionar_creacion_proceso(paquete_proc->path, paquete_proc->prioridad);
                free(paquete_proc);
                break;
            }

            case MOTIVO_FIN_QUANTUM:{
                t_cpu* cpu=obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;
                if(pcb!=NULL){
                    int estado_anterior=pcb->estado;
                    pcb->estado = READY;

                    //logs

                    queue_push(cola_ready,pcb);

                    cpu->pcb_actual=NULL;
                    cpu->ocupada=false;

                    //aviso a los planis
                }else{
                    //error
                }
                break;
            }

            case MOTIVO_EXIT:{
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;

                if(pcb==NULL){
                    //error
                }

                int estado_ant=pcb->estado;
                pcb->estado=EXIT;

                //log

                mandar_mensaje_liberar_memoria(pcb->PID);

                if(pcb->path) free(pcb->path);
                free(pcb);
                cpu->pcb_actual=NULL;
                cpu->ocupada=false;
                //post a cpus libres
                break;
            }

            case OP_IO_SLEEP: {
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;
                int offset = 0;
                
                int length_nombre_io;
                memcpy(&length_nombre_io, paquete->buffer->stream + offset, sizeof(int));
                offset += sizeof(int);
                
                char* nombre_io = malloc(length_nombre_io);
                memcpy(nombre_io, paquete->buffer->stream + offset, length_nombre_io);
                offset += length_nombre_io;
                
                int unidades_trabajo;
                memcpy(&unidades_trabajo, paquete->buffer->stream + offset, sizeof(int));
                
                pcb->estado = BLOCKED;
                list_add(lista_blocked, pcb);

                t_io* modulo_io = buscar_struct_io(nombre_io);
                
                if(modulo_io != NULL){
                    if(modulo_io->ocupada){
                        t_peticion_io* peticion = malloc(sizeof(t_peticion_io));
                        peticion->pcb = pcb;
                        peticion->unidades_trabajo = unidades_trabajo;
                        queue_push(modulo_io->cola_peticiones, peticion);
                    } else {
                        modulo_io->ocupada = true;
                        
                        t_buffer* buffer = malloc(sizeof(t_buffer));
                        buffer->size = sizeof(uint32_t) + sizeof(int);
                        buffer->stream = malloc(buffer->size);
                        int offset_io = 0;
                        memcpy(buffer->stream + offset_io, &(pcb->PID), sizeof(uint32_t));
                        offset_io += sizeof(uint32_t);
                        memcpy(buffer->stream + offset_io, &unidades_trabajo, sizeof(int));
                        empaquetar(buffer, modulo_io->socket, OPIO_EXECUTE_PROC);
                    }
                }

                cpu->pcb_actual = NULL;
                cpu->ocupada = false;
                
                free(nombre_io);
                pthread_t hilo_timer;
                uint32_t* pid_arg = malloc(sizeof(uint32_t));
                *pid_arg = pcb->PID;
                pthread_create(&hilo_timer, NULL, controlar_suspension, pid_arg);
                pthread_detach(hilo_timer);

                break;
            }
            case SYSCALL_MUTEX_CREATE: {
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;

                int offset = 0;
                int length_nombre;
                memcpy(&length_nombre, paquete->buffer->stream + offset, sizeof(int));
                offset += sizeof(int);

                char* nombre_recurso = malloc(length_nombre);
                memcpy(nombre_recurso, paquete->buffer->stream + offset, length_nombre);

    
                t_recurso* recurso = buscar_recurso(nombre_recurso);

                if (recurso == NULL) {
                    // Inicializamos la estructura del nuevo Mutex
                    t_recurso* nuevo_recurso = malloc(sizeof(t_recurso));
                    nuevo_recurso->nombre = string_duplicate(nombre_recurso);
                    nuevo_recurso->instancias = 1; // Un Mutex arranca disponible (1)
                    nuevo_recurso->cola_bloqueados = queue_create();
                    nuevo_recurso->duenio = NULL;

                    list_add(lista_recursos, nuevo_recurso);
                } 

                free(nombre_recurso);
                mandar_proc_a_cpu(pcb, cpu);
                break;
            }

            case SYSCALL_MUTEX_LOCK:{
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;

                int offset=0;
                int length_nombre;
                memcpy(&length_nombre,paquete->buffer->stream+offset,sizeof(int));
                offset+=sizeof(int);
                char* nombre_recurso = malloc(length_nombre);
                memcpy(nombre_recurso, paquete->buffer->stream+offset,length_nombre);

                t_recurso* recurso = buscar_recurso(nombre_recurso);

                if(recurso!=NULL){
                    recurso->instancias--;

                    if(recurso->instancias < 0){
                        int estado_anterior = pcb->estado;
                        pcb->estado=BLOCKED;

                        //logs

                        queue_push(recurso->cola_bloqueados,pcb);

                        cpu->pcb_actual=NULL;
                        cpu->ocupada=false;
                        aplicar_herencia_prioridad(recurso,pcb);
                        //sem a cpu libres

                    }else{
                        recurso->duenio=pcb;
                        int respuesta = 1;
                        //log
                        send(socket_cliente,&respuesta,sizeof(int),0);
                    }
                }else{
                    //log error
                }
                free(nombre_recurso);
                break;
            }

            case SYSCALL_MUTEX_UNLOCK:{
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;

                int offset = 0;
                int length_nombre;
                memcpy(&length_nombre,paquete->buffer->stream+offset,sizeof(int));
                offset+=sizeof(int);

                char* nombre_recurso=malloc(length_nombre);
                memcpy(nombre_recurso,paquete->buffer->stream+offset,length_nombre);

                t_recurso* recurso = buscar_recurso(nombre_recurso);

                if(recurso!=NULL){
                    restaurar_prioridad(pcb);
                    recurso->instancias++;

                    if(recurso->instancias <= 0){
                    t_pcb* pcb_desb = queue_pop(recurso->cola_bloqueados);

                        if(pcb_desb != NULL){
                            int estado_ant = pcb_desb->estado;
                            pcb_desb->estado=READY;

                            //log
                            recurso->duenio=pcb;

                            queue_push(cola_ready,pcb_desb);

                            //sem
                        }
                    }

                int respuesta = 1;
                send(socket_cliente,&respuesta,sizeof(int),0);

                }else{
                    //error
                }
                free(nombre_recurso);
                break;
            }
            case OP_MOTIVO_COMPACTACION:{
                t_cpu* cpu = obtener_cpu(socket_cliente);
                t_pcb* pcb = cpu->pcb_actual;
                if(pcb != NULL) {
                    pcb->estado = READY;
                    log_info(logger, "## (%d) Pasa del estado EXEC al estado READY", pcb->PID);
            
                    pthread_mutex_lock(&mutex_cola_ready);
                    list_add_in_index(cola_ready->elements, 0, pcb);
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
            
                int offset = 0;
                int id_segmento, tamanio;
                memcpy(&id_segmento, paquete->buffer->stream + offset, sizeof(int));
                offset += sizeof(int);
                memcpy(&tamanio, paquete->buffer->stream + offset, sizeof(int));
                
                log_info(logger, "## (%d) Solicitó syscall: MEM_ALLOC", pcb->PID); 
            
                t_buffer* buffer_km = malloc(sizeof(t_buffer));
                buffer_km->size = sizeof(uint32_t) + sizeof(int) * 2;
                buffer_km->stream = malloc(buffer_km->size);
            
                int offset_km = 0;
                memcpy(buffer_km->stream + offset_km, &(pcb->PID), sizeof(uint32_t));
                offset_km += sizeof(uint32_t);
                memcpy(buffer_km->stream + offset_km, &id_segmento, sizeof(int));
                offset_km += sizeof(int);
                memcpy(buffer_km->stream + offset_km, &tamanio, sizeof(int));
            
                empaquetar(buffer_km, socket_conexion, OPKM_CREAR_SEGMENTO);
                
                sem_wait(&sem_respuesta_alloc); 
            
                if (respuesta_alloc == 1){
                    mandar_proc_a_cpu(pcb, cpu);
                    
                } else if (respuesta_alloc == 2){ 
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
                    compactacion_en_curso = false;
                    
                    pthread_mutex_lock(&mutex_cola_ready);
                    int listos = queue_size(cola_ready);
                    pthread_mutex_unlock(&mutex_cola_ready);
                    for(int i=0; i<listos; i++) sem_post(&sem_procesos_en_ready);
                    mandar_proc_a_cpu(pcb, cpu); 
                    
                } else {
                    log_error(logger, "Out of Memory para el proceso %d", pcb->PID);
                }
                break;
            }
        }
            eliminar_paquete(paquete);
    }
    close(socket_cliente);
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
    list_add(lista_ios, modulo_io);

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
                    queue_push(cola_ready, pcb);
                }
                
                t_io* io_actual = buscar_io_por_socket(socket_cliente);
                
                if(io_actual != NULL){
                    if(!queue_is_empty(io_actual->cola_peticiones)){
                        t_peticion_io* sig_peticion = queue_pop(io_actual->cola_peticiones);
                        
                        t_buffer* buffer = malloc(sizeof(t_buffer));
                        buffer->size = sizeof(uint32_t) + sizeof(int);
                        buffer->stream = malloc(buffer->size);
                        int offset_io = 0;
                        memcpy(buffer->stream + offset_io, &(sig_peticion->pcb->PID), sizeof(uint32_t));
                        offset_io += sizeof(uint32_t);
                        memcpy(buffer->stream + offset_io, &(sig_peticion->unidades_trabajo), sizeof(int));
                        empaquetar(buffer, io_actual->socket, OPIO_EXECUTE_PROC);
                        
                        free(sig_peticion);
                    } else {
                        io_actual->ocupada = false;
                    }
                }
                break;
            }
        }
        eliminar_paquete(paquete);
    }
    close(socket_cliente);
}

t_cpu* obtener_cpu(int socket_des){
    t_cpu* cpu = NULL;
    for(int i =0;i<list_size(lista_cpus);i++){
        t_cpu* cpuX = list_get(lista_cpus,i);
        if(cpuX->socket ==socket_des){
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
    empaquetar(buffer,socket_conexion,OPKM_MEM_LIBRE);
}

void* escuchar_kernel_memory(void* arg){
    int socket_memoria = *(int*)arg;
    int cod_op;

    log_info(logger, "Hilo escuchador de Kernel Memory iniciado.");

    while (1) {
        int bytes = recv(socket_memoria, &cod_op, sizeof(int), MSG_WAITALL);

        if (bytes <= 0) {
            log_error(logger, "Se perdió la conexión con Kernel Memory.");
            return NULL;
        }

        switch (cod_op) {
            case OPKM_FIN_COMPACTACION:
                log_info(logger, "## Fin de compactación");
                sem_post(&sem_fin_compactacion); 
                break;
            case OPKM_NUEVO_STICK:
                sem_post(&sem_eventos_memoria); 
                break;
            case OPKM_RESPUESTA_ESPACIO:
                recv(socket_memoria, &respuesta_espacio_global, sizeof(int), MSG_WAITALL);
                sem_post(&sem_respuesta_espacio); 
                break;
            case OPKM_RESPUESTA_ALLOC:
                recv(socket_memoria, &respuesta_alloc, sizeof(int), MSG_WAITALL);
                sem_post(&sem_respuesta_alloc);
                break;
            default:
                log_warning(logger, "Operación de Memoria recibida: %d", cod_op);
                break;
        }
    }
    return NULL;
}

//-------------------- AUXILIARES ----------------------

t_pcb* buscar_pcb_global(int pid){
    t_pcb* pcb= NULL;

    if(lista_blocked ==NULL || list_is_empty(lista_blocked)){
        return NULL;
    }

    for(int i=0 ;i <list_size(lista_blocked);i++){
        t_pcb* pcbX = list_get(lista_blocked,i);
        if(pcbX->PID == pid){
            pcb = pcbX;
            list_remove(lista_blocked,i);
            break;
        }
    }
    return pcb;
}

t_recurso* buscar_recurso(char* nombre_recurso){
    t_recurso* recurso = NULL;

    if(lista_recursos !=NULL && !list_is_empty(lista_recursos)){
        for(int i = 0; i<list_size(lista_recursos);i++){
            t_recurso* recursoX = list_get(lista_recursos,i);
            if(strcmp(recurso->nombre, nombre_recurso) == 0){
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

void aplicar_herencia_prioridad(t_recurso* recurso, t_pcb* pcb_bloqueado){
    t_pcb* pcb_x= recurso->duenio;

    if (pcb_x != NULL && pcb_x->prioridad > pcb_bloqueado->prioridad) {
        int anterior = pcb_x->prioridad;
        pcb_x->prioridad = pcb_bloqueado->prioridad;
        
        log_info(logger, "## %d Cambio de prioridad: %d %d", pcb_x->PID, anterior, pcb_x->prioridad);
    }
}

void restaurar_prioridad(t_pcb* pcb){
    if (pcb->prioridad != pcb->prioridad_original) {
        int anterior = pcb->prioridad;
        pcb->prioridad = pcb->prioridad_original;
        log_info(logger, "## %d Cambio de prioridad: %d %d", pcb->PID, anterior, pcb->prioridad);
    }
}

