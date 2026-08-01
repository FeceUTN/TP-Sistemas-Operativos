#include <headers/conexion.h>

pthread_mutex_t mutex_socket_kmem = PTHREAD_MUTEX_INITIALIZER;

int crear_server(){
    server_fd = iniciar_servidor(puerto_escucha);
    if(server_fd < 0){
        log_error(logger, "No se pudo iniciar el servidor");
        return -1;
    }
    log_info(logger, "Servidor iniciado en puerto: %ld", puerto_escucha);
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

void saltear_contexto_cpu(t_buffer* buffer, uint32_t* pid_out){
    uint32_t pid = buffer_leer_uint32(buffer);
    buffer_leer_uint32(buffer);
    buffer_leer_uint8(buffer);
    buffer_leer_uint8(buffer);
    buffer_leer_uint8(buffer);
    buffer_leer_uint8(buffer);
    buffer_leer_uint32(buffer);
    buffer_leer_uint32(buffer);
    buffer_leer_uint32(buffer);
    buffer_leer_uint32(buffer);
    buffer_leer_uint32(buffer);
    buffer_leer_uint32(buffer);
    uint32_t cant_segmentos = buffer_leer_uint32(buffer);
    for(uint32_t i = 0; i < cant_segmentos; i++){
        buffer_leer_uint32(buffer);
        buffer_leer_uint32(buffer);
        buffer_leer_uint32(buffer);
    }
    if(pid_out) *pid_out = pid;
}

char** leer_args_syscall(t_buffer* buffer, int* argc_out){
    uint8_t argc = buffer_leer_uint8(buffer);
    char** args = malloc(sizeof(char*) * (argc > 0 ? argc : 1));
    for(uint8_t i = 0; i < argc; i++){
        args[i] = buffer_leer_string(buffer);
    }
    *argc_out = (int) argc;
    return args;
}

void liberar_args(char** args, int argc){
    for(int i = 0; i < argc; i++) free(args[i]);
    free(args);
}

bool parsear_numero(const char* str, unsigned long* out){
    if(str == NULL || *str == '\0') return false;
    char* fin = NULL;
    unsigned long valor = strtoul(str, &fin, 10);
    if(fin == str || *fin != '\0') return false;
    *out = valor;
    return true;
}

void* atender_cliente(void* arg){
    int socket_cliente = *(int*) arg;
    free(arg);

    t_paquete* paquete = recibir_paquete(socket_cliente);

    if(paquete == NULL){
        log_error(logger, "Handshake incompleto o fallido, se cierra el socket %d", socket_cliente);
        close(socket_cliente);
        return NULL;
    }

    int cpu_id = -1;

    switch(paquete->codigo_operacion){
        case HSK_CPU:
            leer_de_buffer(paquete->buffer, &cpu_id, sizeof(int));
            log_info(logger, "## CPU %d Conectada", cpu_id);
            eliminar_paquete(paquete);
            manejar_conexion_cpu(socket_cliente, cpu_id);
            break;

        case HSK_CPU_INTERRUPT:
            leer_de_buffer(paquete->buffer, &cpu_id, sizeof(int));
            log_info(logger, "## CPU %d Conectada (canal interrupt)", cpu_id);
            eliminar_paquete(paquete);
            manejar_conexion_cpu_interrupt(socket_cliente, cpu_id);
            break;

        case HSK_IO:
            manejar_conexion_io(socket_cliente, paquete);
            break;

        default:
            log_error(logger, "Handshake desconocido: %d", paquete->codigo_operacion);
            eliminar_paquete(paquete);
            close(socket_cliente);
            break;
    }
    return NULL;
}

void liberar_cpu(t_cpu* cpu){
    if(cpu == NULL) return;
    pthread_mutex_lock(&mutex_lista_cpus);
    cpu->pcb_actual = NULL;
    cpu->ocupada = false;
    cpu->motivo_interrupcion = INT_NINGUNA;
    cpu->en_espera_kmem = false;
    pthread_mutex_unlock(&mutex_lista_cpus);
    sem_post(&cpus_libres);
}

void marcar_espera_kmem(t_cpu* cpu, bool en_espera){
    if(cpu == NULL) return;
    pthread_mutex_lock(&mutex_lista_cpus);
    cpu->en_espera_kmem = en_espera;
    pthread_mutex_unlock(&mutex_lista_cpus);
}

void desconectar_cpu(t_cpu* cpu){
    if(cpu == NULL) return;

    pthread_mutex_lock(&mutex_lista_cpus);
    cpu->conectada = false;
    t_pcb* pcb_huerfano = cpu->pcb_actual;
    cpu->pcb_actual = NULL;
    bool estaba_ocupada = cpu->ocupada;
    cpu->ocupada = false;
    if(cpu->socket_interrupt > 0) close(cpu->socket_interrupt);
    cpu->socket_interrupt = -1;
    list_remove_element(lista_cpus, cpu);
    int id = cpu->cpu_id;
    pthread_mutex_unlock(&mutex_lista_cpus);

    log_warning(logger, "## CPU %d desconectada", id);

    if(pcb_huerfano != NULL){
        pcb_huerfano->estado = READY;
        log_info(logger, "## (%d) Pasa del estado EXEC al estado READY", pcb_huerfano->PID);
        encolar_en_ready(pcb_huerfano, true);
    }
    if(!estaba_ocupada){
        sem_trywait(&cpus_libres);
    }
    free(cpu);
}

void enviar_interrupcion(t_cpu* cpu, t_motivo_interrupcion motivo){
    pthread_mutex_lock(&mutex_lista_cpus);
    if(!cpu->conectada || cpu->pcb_actual == NULL || cpu->socket_interrupt <= 0){
        if(cpu->socket_interrupt <= 0){
            log_error(logger, "CPU %d no tiene canal de interrupt conectado", cpu->cpu_id);
        }
        pthread_mutex_unlock(&mutex_lista_cpus);
        return;
    }
    cpu->motivo_interrupcion = motivo;
    uint32_t pid = (uint32_t) cpu->pcb_actual->PID;
    int fd = cpu->socket_interrupt;
    pthread_mutex_unlock(&mutex_lista_cpus);

    t_buffer* buffer = crear_buffer(sizeof(uint32_t));
    agregar_a_buffer(buffer, &pid, sizeof(uint32_t));
    empaquetar(buffer, fd, OP_INTERRUPT_FIN_QUANTUM);
}

void manejar_conexion_cpu(int socket_cliente, int cpu_id){
    t_cpu* nueva_cpu = malloc(sizeof(t_cpu));
    nueva_cpu->cpu_id = cpu_id;
    nueva_cpu->socket = socket_cliente;
    nueva_cpu->socket_interrupt = -1;
    nueva_cpu->ocupada = false;
    nueva_cpu->conectada = true;
    nueva_cpu->motivo_interrupcion = INT_NINGUNA;
    nueva_cpu->generacion = 0;
    nueva_cpu->pcb_actual = NULL;
    nueva_cpu->en_espera_kmem = false;

    pthread_mutex_lock(&mutex_lista_cpus);
    list_add(lista_cpus, nueva_cpu);
    pthread_mutex_unlock(&mutex_lista_cpus);

    sem_post(&cpus_libres);

    while(1){
        t_paquete* paquete = recibir_paquete(socket_cliente);

        if(paquete==NULL){
            log_warning(logger, "## Se perdio la conexion con la CPU %d", cpu_id);
            break;
        }

        t_cpu* cpu = obtener_cpu(socket_cliente);
        if(cpu == NULL){ eliminar_paquete(paquete); break; }

        switch(paquete->codigo_operacion){
            case OP_SYSCALL:{
                uint32_t pid_ctx = 0;
                saltear_contexto_cpu(paquete->buffer, &pid_ctx);
                uint8_t tipo = buffer_leer_uint8(paquete->buffer);
                int argc = 0;
                char** args = leer_args_syscall(paquete->buffer, &argc);

                t_pcb* pcb = cpu->pcb_actual;
                if(pcb == NULL){
                    log_error(logger, "## Syscall recibida de CPU %d sin proceso asociado", cpu_id);
                    liberar_args(args, argc);
                    break;
                }


                marcar_espera_kmem(cpu, true);

                switch(tipo){

                    case SYSCALL_INIT_PROC:{
                        log_info(logger, "## (%d) - Solicitó syscall: INIT_PROC", pcb->PID);
                        if(argc >= 2){
                            unsigned long prioridad = 0;
                            if(!parsear_numero(args[1], &prioridad)){
                                log_error(logger, "INIT_PROC con prioridad no numerica: '%s'", args[1]);
                            }else{
                                gestionar_creacion_proceso(args[0], (int)prioridad);
                            }
                        }else{
                            log_error(logger, "INIT_PROC con argumentos insuficientes (argc=%d)", argc);
                        }
                        mandar_proc_a_cpu(pcb, cpu);
                        break;
                    }

                    case SYSCALL_SLEEP:{
                        log_info(logger, "## (%d) - Solicitó syscall: SLEEP", pcb->PID);
                        unsigned long tiempo = 0;
                        if(argc < 1 || !parsear_numero(args[0], &tiempo)){
                            log_error(logger, "SLEEP con tiempo invalido");
                            mandar_proc_a_cpu(pcb, cpu);
                            break;
                        }

                        pcb->estado = BLOCKED;
                        pthread_mutex_lock(&mutex_lista_blocked);
                        uint64_t seq_bloqueo = ++pcb->block_seq;
                        list_add(lista_blocked, pcb);
                        pthread_mutex_unlock(&mutex_lista_blocked);
                        log_info(logger, "## (%d) Pasa del estado EXEC al estado BLOCK", pcb->PID);

                        liberar_cpu(cpu);

                        pthread_mutex_lock(&mutex_lista_ios);
                        t_io* modulo_io = buscar_struct_io("SLEEP");
                        if(modulo_io != NULL){
                            t_peticion_io* peticion = malloc(sizeof(t_peticion_io));
                            peticion->pcb = pcb;
                            peticion->tipo = PETICION_IO_GENERICA;
                            peticion->unidades_de_trabajo = (int)tiempo;
                            peticion->direccion_logica = 0;
                            peticion->tamanio = 0;
                            peticion->block_seq_pedido = seq_bloqueo;

                            if(modulo_io->ocupada){
                                queue_push(modulo_io->cola_peticiones, peticion);
                            }else{
                                modulo_io->ocupada = true;
                                modulo_io->peticion_actual = peticion;
                                enviar_pid_y_parametro(modulo_io->socket, OP_IO_SLEEP, (uint32_t)pcb->PID, (uint32_t)tiempo);
                            }
                            pthread_mutex_unlock(&mutex_lista_ios);
                            lanzar_timer_suspension(pcb->PID, seq_bloqueo);
                        }else{
                            pthread_mutex_unlock(&mutex_lista_ios);
                            log_error(logger, "## No hay modulo SLEEP conectado - Finalizando (%d)", pcb->PID);
                            remover_pcb_de_bloqueados(pcb->PID);
                            log_pasaje_a_exit(pcb);
                            pcb->estado = EXIT;
                            log_info(logger, "## (%d) finalizó su ejecución con motivo de ERROR_IO", pcb->PID);
                            mandar_mensaje_liberar_memoria(pcb->PID);
                            pthread_mutex_lock(&mutex_lista_procesos_global);
                            list_remove_element(lista_procesos_global, pcb);
                            pthread_mutex_unlock(&mutex_lista_procesos_global);
                            liberar_pcb(pcb);
                            sem_post(&sem_eventos_memoria);
                        }
                        break;
                    }

                    case SYSCALL_STDIN:
                    case SYSCALL_STDOUT:{
                        bool es_stdin = (tipo == SYSCALL_STDIN);
                        log_info(logger, "## (%d) - Solicitó syscall: %s", pcb->PID,
                                 es_stdin ? "STDIN" : "STDOUT");

                        unsigned long dir = 0, tam = 0;
                        if(argc < 2 || !parsear_numero(args[0], &dir) || !parsear_numero(args[1], &tam)){
                            log_error(logger,
                                "## (%d) %s con argumentos no numericos ('%s','%s'). "
                                "La CPU tiene que resolver los registros y traducir por MMU "
                                "antes de mandar la syscall (ver exec_stdin/exec_stdout).",
                                pcb->PID, es_stdin ? "STDIN" : "STDOUT",
                                argc > 0 ? args[0] : "-", argc > 1 ? args[1] : "-");
                            mandar_proc_a_cpu(pcb, cpu);
                            break;
                        }

                        pcb->estado = BLOCKED;
                        pthread_mutex_lock(&mutex_lista_blocked);
                        uint64_t seq_bloqueo = ++pcb->block_seq;
                        list_add(lista_blocked, pcb);
                        pthread_mutex_unlock(&mutex_lista_blocked);
                        log_info(logger, "## (%d) Pasa del estado EXEC al estado BLOCK", pcb->PID);

                        liberar_cpu(cpu);

                        pthread_mutex_lock(&mutex_lista_ios);
                        t_io* modulo_io = buscar_struct_io(es_stdin ? "STDIN" : "STDOUT");
                        if(modulo_io != NULL){
                            t_peticion_io* peticion = malloc(sizeof(t_peticion_io));
                            peticion->pcb = pcb;
                            peticion->tipo = es_stdin ? PETICION_IO_STDIN : PETICION_IO_STDOUT;
                            peticion->direccion_logica = (uint32_t)dir;
                            peticion->tamanio = (int)tam;
                            peticion->unidades_de_trabajo = 0;
                            peticion->block_seq_pedido = seq_bloqueo;

                            if(modulo_io->ocupada){
                                queue_push(modulo_io->cola_peticiones, peticion);
                                pthread_mutex_unlock(&mutex_lista_ios);
                            }else{
                                modulo_io->ocupada = true;
                                modulo_io->peticion_actual = peticion;
                                int socket_io = modulo_io->socket;
                                pthread_mutex_unlock(&mutex_lista_ios);
                                if(es_stdin){
                                    enviar_pid_y_parametro(socket_io, OP_IO_STDIN,
                                                           (uint32_t)pcb->PID, (uint32_t)tam);
                                }else{
                                    solicitar_lectura_memoria(pcb->PID, (uint32_t)dir,
                                                              (int)tam, OPKM_LECTURA_STDOUT);
                                }
                            }
                            lanzar_timer_suspension(pcb->PID, seq_bloqueo);
                        }else{
                            pthread_mutex_unlock(&mutex_lista_ios);
                            log_error(logger, "## No hay modulo %s conectado - Finalizando (%d)",
                                      es_stdin ? "STDIN" : "STDOUT", pcb->PID);
                            remover_pcb_de_bloqueados(pcb->PID);
                            log_pasaje_a_exit(pcb);
                            pcb->estado = EXIT;
                            log_info(logger, "## (%d) finalizó su ejecución con motivo de ERROR_IO", pcb->PID);
                            mandar_mensaje_liberar_memoria(pcb->PID);
                            pthread_mutex_lock(&mutex_lista_procesos_global);
                            list_remove_element(lista_procesos_global, pcb);
                            pthread_mutex_unlock(&mutex_lista_procesos_global);
                            liberar_pcb(pcb);
                            sem_post(&sem_eventos_memoria);
                        }
                        break;
                    }

                    case SYSCALL_MUTEX_CREATE:{
                        log_info(logger, "## (%d) - Solicitó syscall: MUTEX_CREATE", pcb->PID);
                        if(argc < 1){ mandar_proc_a_cpu(pcb, cpu); break; }

                        pthread_mutex_lock(&mutex_lista_recursos);
                        if(buscar_recurso(args[0]) == NULL){
                            t_recurso* nuevo = malloc(sizeof(t_recurso));
                            nuevo->nombre = string_duplicate(args[0]);
                            nuevo->instancias = 1;
                            nuevo->cola_bloqueados = queue_create();
                            nuevo->duenio = NULL;
                            pthread_mutex_init(&nuevo->mutex_recursos, NULL);
                            list_add(lista_recursos, nuevo);
                        }
                        pthread_mutex_unlock(&mutex_lista_recursos);

                        mandar_proc_a_cpu(pcb, cpu);
                        break;
                    }

                    case SYSCALL_MUTEX_LOCK:{
                        log_info(logger, "## (%d) - Solicitó syscall: MUTEX_LOCK", pcb->PID);
                        if(argc < 1){ mandar_proc_a_cpu(pcb, cpu); break; }

                        pthread_mutex_lock(&mutex_lista_recursos);
                        t_recurso* recurso = buscar_recurso(args[0]);

                        if(recurso == NULL){
                            pthread_mutex_unlock(&mutex_lista_recursos);
                            log_error(logger, "## (%d) MUTEX_LOCK sobre mutex inexistente '%s'", pcb->PID, args[0]);
                            mandar_proc_a_cpu(pcb, cpu);
                            break;
                        }

                        recurso->instancias--;
                        if(recurso->instancias < 0){
                            pcb->estado = BLOCKED;
                            if(pcb->mutex_esperado) free(pcb->mutex_esperado);
                            pcb->mutex_esperado = string_duplicate(args[0]);
                            log_info(logger, "## (%d) Pasa del estado EXEC al estado BLOCK", pcb->PID);
                            queue_push(recurso->cola_bloqueados, pcb);
                            aplicar_herencia_prioridad(recurso, pcb);
                            pthread_mutex_unlock(&mutex_lista_recursos);

                            pthread_mutex_lock(&mutex_lista_blocked);
                            uint64_t seq_bloqueo_mutex = ++pcb->block_seq;   // invalida timers de bloqueos anteriores
                            list_add(lista_blocked, pcb);
                            pthread_mutex_unlock(&mutex_lista_blocked);
                            lanzar_timer_suspension(pcb->PID, seq_bloqueo_mutex);

                            liberar_cpu(cpu);
                        }else{
                            recurso->duenio = pcb;
                            log_info(logger, "## (%d) Toma el Mutex %s", pcb->PID, args[0]);
                            pthread_mutex_unlock(&mutex_lista_recursos);
                            mandar_proc_a_cpu(pcb, cpu);
                        }
                        break;
                    }

                    case SYSCALL_MUTEX_UNLOCK:{
                        log_info(logger, "## (%d) - Solicitó syscall: MUTEX_UNLOCK", pcb->PID);
                        if(argc < 1){ mandar_proc_a_cpu(pcb, cpu); break; }

                        pthread_mutex_lock(&mutex_lista_recursos);
                        t_recurso* recurso = buscar_recurso(args[0]);

                        if(recurso == NULL){
                            pthread_mutex_unlock(&mutex_lista_recursos);
                            log_error(logger, "## (%d) MUTEX_UNLOCK sobre mutex inexistente '%s'", pcb->PID, args[0]);
                            mandar_proc_a_cpu(pcb, cpu);
                            break;
                        }

                        if(recurso->duenio != pcb){
                            log_warning(logger, "## (%d) intenta liberar el Mutex %s que no tiene tomado",
                                        pcb->PID, args[0]);
                        }
                        log_info(logger, "## (%d) Libera el Mutex %s", pcb->PID, args[0]);

                        restaurar_prioridad(pcb);
                        recurso->instancias++;
                        recurso->duenio = NULL; 
                        t_pcb* pcb_desb = NULL;
                        if(recurso->instancias <= 0){
                            pcb_desb = queue_pop(recurso->cola_bloqueados);
                            if(pcb_desb != NULL) recurso->duenio = pcb_desb;
                        }
                        pthread_mutex_unlock(&mutex_lista_recursos);

                        if(pcb_desb != NULL){
                            bool estaba_suspendido = (pcb_desb->estado == SUSP_BLOCKED);
                            remover_pcb_de_bloqueados(pcb_desb->PID);   // ya busca en lista_blocked Y en lista_susp_block, sirve tal cual
                            if(pcb_desb->mutex_esperado){ free(pcb_desb->mutex_esperado); pcb_desb->mutex_esperado = NULL; }
                            log_info(logger, "## (%d) Toma el Mutex %s", pcb_desb->PID, args[0]);

                            if(estaba_suspendido){
                                pcb_desb->estado = SUSP_READY;
                                pcb_desb->momento_suspension = time(NULL);
                                log_info(logger, "## (%d) Pasa del estado SUSP. BLOCK al estado SUSP. READY", pcb_desb->PID);
                                pthread_mutex_lock(&mutex_lista_susp_ready);
                                list_add(lista_susp_ready, pcb_desb);
                                pthread_mutex_unlock(&mutex_lista_susp_ready);
                                sem_post(&sem_eventos_memoria);
                            }else{
                                pcb_desb->estado = READY;
                                log_info(logger, "## (%d) Pasa del estado BLOCK al estado READY", pcb_desb->PID);
                                encolar_en_ready(pcb_desb, false);
                            }
                        }

                        mandar_proc_a_cpu(pcb, cpu);
                        break;
                    }

                    case SYSCALL_MEM_ALLOC:{
                        log_info(logger, "## (%d) - Solicitó syscall: MEM_ALLOC", pcb->PID);
                        unsigned long id_seg = 0, tam = 0;
                        if(argc < 2 || !parsear_numero(args[0], &id_seg) || !parsear_numero(args[1], &tam)){
                            log_error(logger, "MEM_ALLOC con argumentos invalidos");
                            mandar_proc_a_cpu(pcb, cpu);
                            break;
                        }
                        t_espera_kmem espera_alloc = { .resultado = 0 };
                        sem_init(&espera_alloc.sem, 0, 0);

                        pthread_mutex_lock(&mutex_mem_alloc_km);
                        queue_push(cola_espera_alloc, &espera_alloc);
                        solicitar_creacion_segmento((uint32_t)pcb->PID, (int)id_seg, (int)tam);
                        pthread_mutex_unlock(&mutex_mem_alloc_km);

                        sem_wait(&espera_alloc.sem);
                        int resultado = espera_alloc.resultado;
                        sem_destroy(&espera_alloc.sem);

                        if(resultado == 1){
                            mandar_proc_a_cpu(pcb, cpu);

                        }else if(resultado == 2 || resultado == 3){
                            pcb->alloc_pendiente = true;
                            pcb->alloc_seg_id = (int)id_seg;
                            pcb->alloc_tam = (int)tam;

                            pcb->estado = BLOCKED;
                            pthread_mutex_lock(&mutex_lista_blocked);
                            uint64_t seq_bloqueo = ++pcb->block_seq;
                            list_add(lista_blocked, pcb);
                            pthread_mutex_unlock(&mutex_lista_blocked);

                            log_info(logger, "## (%d) Pasa del estado EXEC al estado BLOCK", pcb->PID);
                            if(resultado == 3){
                                log_warning(logger,
                                    "## (%d) Excede memoria total - se requiere conectar un nuevo Memory Stick (segmento %lu de %lu bytes)",
                                    pcb->PID, id_seg, tam);
                            }else{
                                log_info(logger,
                                    "## (%d) Sin memoria disponible para el segmento %lu de %lu bytes - queda esperando",
                                    pcb->PID, id_seg, tam);
                            }

                            pthread_mutex_lock(&mutex_lista_espera_memoria);
                            list_add(lista_espera_memoria, pcb);
                            pthread_mutex_unlock(&mutex_lista_espera_memoria);
                            lanzar_timer_suspension(pcb->PID, seq_bloqueo);

                            liberar_cpu(cpu);

                        }else{
                            log_error(logger, "## (%d) Kernel Memory rechazo la creacion del segmento (pedido invalido)", pcb->PID);
                            log_pasaje_a_exit(pcb);
                            pcb->estado = EXIT;
                            log_info(logger, "## (%d) finalizó su ejecución con motivo de ERROR_MEMORIA", pcb->PID);
                            mandar_mensaje_liberar_memoria(pcb->PID);
                            pthread_mutex_lock(&mutex_lista_procesos_global);
                            list_remove_element(lista_procesos_global, pcb);
                            pthread_mutex_unlock(&mutex_lista_procesos_global);
                            liberar_pcb(pcb);
                            liberar_cpu(cpu);
                            sem_post(&sem_eventos_memoria);
                        }
                        break;
                    }
                    case SYSCALL_MEM_FREE:{
                        log_info(logger, "## (%d) - Solicitó syscall: MEM_FREE", pcb->PID);
                        unsigned long id_seg = 0;
                        if(argc < 1 || !parsear_numero(args[0], &id_seg)){
                            log_error(logger, "MEM_FREE con argumentos invalidos");
                            mandar_proc_a_cpu(pcb, cpu);
                            break;
                        }

                        t_espera_kmem espera_free = { .resultado = 0 };
                        sem_init(&espera_free.sem, 0, 0);

                        pthread_mutex_lock(&mutex_mem_alloc_km);
                        queue_push(cola_espera_alloc, &espera_free);
                        solicitar_eliminacion_segmento((uint32_t)pcb->PID, (int)id_seg);
                        pthread_mutex_unlock(&mutex_mem_alloc_km);

                        sem_wait(&espera_free.sem);
                        sem_destroy(&espera_free.sem);

                        sem_post(&sem_eventos_memoria);
                        mandar_proc_a_cpu(pcb, cpu);
                        break;
                    }

                    default:
                        log_error(logger, "## Tipo de syscall desconocido: %d", tipo);
                        mandar_proc_a_cpu(pcb, cpu);
                        break;
                }

                liberar_args(args, argc);
                break;
            }

            case OP_EXIT_PROCESO:{
                uint32_t pid_ctx = 0;
                saltear_contexto_cpu(paquete->buffer, &pid_ctx);

                t_pcb* pcb = cpu->pcb_actual;
                if(pcb == NULL){
                    log_error(logger, "## EXIT recibido sin proceso asociado a la CPU %d", cpu_id);
                    break;
                }

                log_pasaje_a_exit(pcb);
                pcb->estado = EXIT;
                log_info(logger, "## (%d) finalizó su ejecución con motivo de SUCCESS", pcb->PID);

                mandar_mensaje_liberar_memoria(pcb->PID);

                pthread_mutex_lock(&mutex_lista_procesos_global);
                list_remove_element(lista_procesos_global, pcb);
                pthread_mutex_unlock(&mutex_lista_procesos_global);

                liberar_pcb(pcb);
                liberar_cpu(cpu);
                sem_post(&sem_eventos_memoria);
                break;
            }

            case OP_DESALOJO:{
                uint32_t pid_ctx = 0;
                saltear_contexto_cpu(paquete->buffer, &pid_ctx);
                uint8_t motivo_cpu = buffer_leer_uint8(paquete->buffer);

                t_pcb* pcb = cpu->pcb_actual;
                if(pcb == NULL){
                    log_error(logger, "## Desalojo recibido sin proceso asociado a la CPU %d", cpu_id);
                    break;
                }

                if(motivo_cpu == MOTIVO_SEG_FAULT){
                    log_pasaje_a_exit(pcb);
                    pcb->estado = EXIT;
                    log_info(logger, "## (%d) finalizó su ejecución con motivo de SEG_FAULT", pcb->PID);
                    mandar_mensaje_liberar_memoria(pcb->PID);
                    pthread_mutex_lock(&mutex_lista_procesos_global);
                    list_remove_element(lista_procesos_global, pcb);
                    pthread_mutex_unlock(&mutex_lista_procesos_global);
                    liberar_pcb(pcb);
                    liberar_cpu(cpu);
                    sem_post(&sem_eventos_memoria);
                    break;
                }

                pthread_mutex_lock(&mutex_lista_cpus);
                int motivo_real = cpu->motivo_interrupcion;
                pthread_mutex_unlock(&mutex_lista_cpus);

                pcb->estado = READY;
                log_info(logger, "## (%d) Pasa del estado EXEC al estado READY", pcb->PID);

                if(motivo_real == INT_COMPACTACION){
                    encolar_en_ready(pcb, true);
                    pthread_mutex_lock(&mutex_lista_cpus);
                    cpu->pcb_actual = NULL;
                    cpu->ocupada = false;
                    cpu->motivo_interrupcion = INT_NINGUNA;
                    pthread_mutex_unlock(&mutex_lista_cpus);
                    sem_post(&cpus_libres);        
                    sem_post(&sem_desalojo_cpus);
                }else{
                    if(motivo_real == INT_DESALOJO_PRIORIDAD){
                        log_info(logger, "## (%d) - Desalojado por cola más prioritaria", pcb->PID);
                    }else if(motivo_real == INT_FIN_QUANTUM){
                        log_info(logger, "## (%d) - Desalojado por fin de quantum", pcb->PID);
                    }else{
                        log_warning(logger, "## (%d) - OP_DESALOJO con motivo_interrupcion inesperado (%d)", pcb->PID, motivo_real);
                    }
                    encolar_en_ready(pcb, false);
                    liberar_cpu(cpu);
                }
                break;
            }

            default:
                log_warning(logger, "## Opcode desconocido desde CPU %d: %d",
                            cpu_id, paquete->codigo_operacion);
                break;
        }
        eliminar_paquete(paquete);
    }

    close(socket_cliente);
    desconectar_cpu(obtener_cpu(socket_cliente));
}

void manejar_conexion_cpu_interrupt(int socket_cliente, int cpu_id){
    t_cpu* cpu_existente = NULL;
    for(int intento = 0; intento < 100 && cpu_existente == NULL; intento++){
        pthread_mutex_lock(&mutex_lista_cpus);
        for(int i = 0; i < list_size(lista_cpus); i++){
            t_cpu* aux = list_get(lista_cpus, i);
            if(aux->cpu_id == cpu_id && aux->socket_interrupt == -1){
                cpu_existente = aux;
                cpu_existente->socket_interrupt = socket_cliente;
                break;
            }
        }
        pthread_mutex_unlock(&mutex_lista_cpus);
        if(cpu_existente == NULL) usleep(50000);
    }

    if(cpu_existente == NULL){
        log_error(logger, "Llego un Interrupt para la CPU %d pero no aparecio su Dispatch", cpu_id);
        close(socket_cliente);
    }
}

void manejar_conexion_io(int socket_cliente, t_paquete* paquete){
    int tamanio_nombre = paquete->buffer->size;

    if(tamanio_nombre <= 0 || tamanio_nombre > 256){
        log_error(logger, "Handshake de IO invalido");
        eliminar_paquete(paquete);
        close(socket_cliente);
        return;
    }

    char* nombre_io = malloc(tamanio_nombre + 1);
    memcpy(nombre_io, paquete->buffer->stream, tamanio_nombre);
    nombre_io[tamanio_nombre] = '\0';
    
    eliminar_paquete(paquete);

    t_io* modulo_io = malloc(sizeof(t_io));
    modulo_io->nombre = nombre_io;
    modulo_io->socket = socket_cliente;
    modulo_io->ocupada = false;
    modulo_io->cola_peticiones = queue_create();
    modulo_io->peticion_actual = NULL;

    pthread_mutex_lock(&mutex_lista_ios);
    list_add(lista_ios, modulo_io);
    pthread_mutex_unlock(&mutex_lista_ios);

    log_info(logger, "## Modulo IO %s conectado", nombre_io);

    while(1){
        t_paquete* paq_io = recibir_paquete(socket_cliente);
        if(paq_io == NULL) break;

        switch(paq_io->codigo_operacion){
            case OP_IO_FIN: {
                uint32_t pid_desbl;
                leer_de_buffer(paq_io->buffer, &pid_desbl, sizeof(uint32_t));

                pthread_mutex_lock(&mutex_lista_ios);
                t_io* io_actual = buscar_io_por_socket(socket_cliente);
                uint64_t seq_pedido = 0;
                if(io_actual != NULL && io_actual->peticion_actual != NULL){
                    seq_pedido = io_actual->peticion_actual->block_seq_pedido;
                    free(io_actual->peticion_actual);
                    io_actual->peticion_actual = NULL;
                }
                pthread_mutex_unlock(&mutex_lista_ios);
                finalizar_operacion_io_y_ready(pid_desbl, seq_pedido);
                desencolar_siguiente_peticion(io_actual);
                break;
            }

            case OP_IO_FIN_STDIN: {
                uint32_t pid_desbl, tamanio;
                leer_de_buffer(paq_io->buffer, &pid_desbl, sizeof(uint32_t));
                leer_de_buffer(paq_io->buffer, &tamanio, sizeof(uint32_t));

                void* buffer_teclado = malloc(tamanio);
                leer_de_buffer(paq_io->buffer, buffer_teclado, tamanio);

                pthread_mutex_lock(&mutex_lista_ios);
                t_io* io_actual = buscar_io_por_socket(socket_cliente);
                uint32_t dir = 0;
                bool hay_peticion = false;
                uint64_t seq_pedido = 0;
                if(io_actual != NULL && io_actual->peticion_actual != NULL){
                    dir = io_actual->peticion_actual->direccion_logica;
                    seq_pedido = io_actual->peticion_actual->block_seq_pedido;
                    hay_peticion = true;
                    free(io_actual->peticion_actual);
                    io_actual->peticion_actual = NULL;
                }
                pthread_mutex_unlock(&mutex_lista_ios);

                if(hay_peticion){
                    t_pcb* pcb_stdin = buscar_pcb_global((int)pid_desbl);
                    if(pcb_stdin != NULL && pcb_stdin->estado == SUSP_BLOCKED){
                        if(pcb_stdin->mem_op_buffer) free(pcb_stdin->mem_op_buffer);
                        pcb_stdin->mem_op_pendiente = true;
                        pcb_stdin->mem_op_sentido = MEM_OP_ESCRITURA;
                        pcb_stdin->mem_op_direccion = dir;
                        pcb_stdin->mem_op_tamanio = (int)tamanio;
                        pcb_stdin->mem_op_buffer = malloc(tamanio);
                        memcpy(pcb_stdin->mem_op_buffer, buffer_teclado, tamanio);
                        finalizar_operacion_io_y_ready(pid_desbl, seq_pedido);
                    }else if(pcb_stdin != NULL){
                        pcb_stdin->block_seq_op_mem = seq_pedido;
                        solicitar_escritura_memoria(pid_desbl, dir, (int)tamanio, buffer_teclado);
                    }
                }else{
                    log_error(logger, "## Fin de STDIN para PID %u sin peticion activa", pid_desbl);
                    finalizar_operacion_io_y_ready(pid_desbl, seq_pedido);
                }

                free(buffer_teclado);
                desencolar_siguiente_peticion(io_actual);
                break;
            }

            default:
                log_warning(logger, "## Opcode desconocido desde IO: %d", paq_io->codigo_operacion);
                break;
        }
        eliminar_paquete(paq_io);
    }

    pthread_mutex_lock(&mutex_lista_ios);
    t_io* io_muerta = buscar_io_por_socket(socket_cliente);
    if(io_muerta != NULL){
        log_warning(logger, "## Modulo IO %s desconectado", io_muerta->nombre);
        list_remove_element(lista_ios, io_muerta);
        free(io_muerta->nombre);
        queue_destroy(io_muerta->cola_peticiones);
        free(io_muerta);
    }
    pthread_mutex_unlock(&mutex_lista_ios);
    close(socket_cliente);
}

void* escuchar_kernel_memory(void* arg){
    int socket_memoria = *(int*)arg;

    log_info(logger, "Hilo escuchador de Kernel Memory iniciado.");

    while (1){
        t_paquete* paquete = recibir_paquete(socket_memoria);

        if (paquete == NULL){
            log_error(logger, "Se perdio la conexion con Kernel Memory.");
            disparar_bsod();
            return NULL;
        }

        switch (paquete->codigo_operacion){
            case OPKM_COMPACTAR:
                ejecutar_compactacion();
                break;

            case OPKM_FIN_COMPACTACION:
                log_info(logger, "## Fin de compactación");
                reanudar_planificacion();
                sem_post(&sem_fin_compactacion);
                sem_post(&sem_eventos_memoria);
                break;

            case OPKM_MEM_CORRUPTA:
                log_error(logger, "## Kernel Memory reporto memoria corrupta");
                eliminar_paquete(paquete);
                disparar_bsod();
                return NULL;

            case OPKM_NUEVO_STICK:
                log_info(logger, "## Se conecto un nuevo Memory Stick, hay mas memoria disponible");
                sem_post(&sem_eventos_memoria);
                break;

            case OPKM_RESPUESTA_ESPACIO:
                leer_de_buffer(paquete->buffer, &respuesta_espacio_global, sizeof(int));
                sem_post(&sem_respuesta_espacio);
                break;

            case OPKM_RESPUESTA_ALLOC: {
                int resultado;
                leer_de_buffer(paquete->buffer, &resultado, sizeof(int));

                pthread_mutex_lock(&mutex_mem_alloc_km);
                t_espera_kmem* espera = queue_is_empty(cola_espera_alloc) ? NULL : queue_pop(cola_espera_alloc);
                pthread_mutex_unlock(&mutex_mem_alloc_km);

                if(espera != NULL){
                    espera->resultado = resultado;
                    sem_post(&espera->sem);
                }else{
                    log_error(logger, "## Respuesta de ALLOC/FREE sin peticion pendiente");
                }
                break;
            }

            case OPKM_RESPUESTA_INIT: {
                int resultado;
                leer_de_buffer(paquete->buffer, &resultado, sizeof(int));

                pthread_mutex_lock(&mutex_init_proc_km);
                t_espera_kmem* espera = queue_is_empty(cola_espera_init_proc) ? NULL : queue_pop(cola_espera_init_proc);
                pthread_mutex_unlock(&mutex_init_proc_km);

                if(espera != NULL){
                    espera->resultado = resultado;
                    sem_post(&espera->sem);
                }else{
                    log_error(logger, "## Respuesta de INIT_PROC sin peticion pendiente");
                }
                break;
            }

            case OPKM_RESPUESTA_LECTURA_STDOUT:{
                uint32_t pid;
                int tamanio;
                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &tamanio, sizeof(int));

                void* datos_leidos = malloc(tamanio);
                leer_de_buffer(paquete->buffer, datos_leidos, tamanio);

                t_io* modulo_io = buscar_io_activa_por_pid(pid);
                int socket_destino = (modulo_io != NULL) ? modulo_io->socket : -1;

                if(socket_destino < 0){
                    /* No hay ningun dispositivo con esta peticion activa: puede
                     * ser una lectura que se disparo recien al des-suspender el
                     * proceso (ver evaluar_des_suspension), cuyo socket de
                     * destino quedo guardado en el PCB. */
                    t_pcb* pcb_lectura = buscar_pcb_global((int)pid);
                    if(pcb_lectura != NULL && pcb_lectura->mem_op_socket_io >= 0){
                        socket_destino = pcb_lectura->mem_op_socket_io;
                        pcb_lectura->mem_op_socket_io = -1;
                    }
                }

                if(socket_destino >= 0){
                    uint32_t tam_u32 = (uint32_t) tamanio;
                    t_buffer* buffer_io = crear_buffer(sizeof(uint32_t)*2 + tamanio);
                    agregar_a_buffer(buffer_io, &pid, sizeof(uint32_t));
                    agregar_a_buffer(buffer_io, &tam_u32, sizeof(uint32_t));
                    agregar_a_buffer(buffer_io, datos_leidos, tamanio);
                    empaquetar(buffer_io, socket_destino, OP_IO_STDOUT);
                }else{
                    log_error(logger, "## Lectura de STDOUT para PID %u sin IO activa", pid);
                }
                free(datos_leidos);
                break;
            }

            case OPKM_RESPUESTA_WRITE_OK:{
                uint32_t pid;
                leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
                t_pcb* pcb_write_ok = buscar_pcb_global((int)pid);
                if(pcb_write_ok != NULL){
                    finalizar_operacion_io_y_ready(pid, pcb_write_ok->block_seq_op_mem);
                }
                break;
            }

            default:
                log_warning(logger, "Operacion de Memoria no contemplada: %d", paquete->codigo_operacion);
                break;
        }
        eliminar_paquete(paquete);
    }
    return NULL;
}

void disparar_bsod(){
    log_error(logger, "Se ha gatillado el Blue Screen of Death (BSOD)");

    pausar_planificacion();

    pthread_mutex_lock(&mutex_lista_procesos_global);
    int cantidad_procesos = list_size(lista_procesos_global);

    for (int i = 0; i < cantidad_procesos; i++) {
        t_pcb* pcb = list_get(lista_procesos_global, i);
        log_pasaje_a_exit(pcb);
        pcb->estado = EXIT;
        log_info(logger, "## (%d) finalizó su ejecución con motivo de BSOD", pcb->PID);
        liberar_pcb(pcb);
    }

    list_destroy(lista_procesos_global);
    lista_procesos_global = NULL;
    pthread_mutex_unlock(&mutex_lista_procesos_global);

    if(lista_espera_memoria) list_clean(lista_espera_memoria);
    pthread_mutex_unlock(&mutex_lista_espera_memoria);

    pthread_mutex_lock(&mutex_lista_blocked);
    if(lista_blocked) list_clean(lista_blocked);
    pthread_mutex_unlock(&mutex_lista_blocked);

    pthread_mutex_lock(&mutex_lista_susp_block);
    if(lista_susp_block) list_clean(lista_susp_block);
    pthread_mutex_unlock(&mutex_lista_susp_block);

    pthread_mutex_lock(&mutex_lista_susp_ready);
    if(lista_susp_ready) list_clean(lista_susp_ready);
    pthread_mutex_unlock(&mutex_lista_susp_ready);

    pthread_mutex_lock(&mutex_cola_ready);
    if(usa_cmn){
        for(int i = 0; i < nivel_cmn; i++){
            if(colas_multinivel[i]) list_clean(colas_multinivel[i]->elements);
        }
    }else if(cola_ready){
        list_clean(cola_ready->elements);
    }
    pthread_mutex_unlock(&mutex_cola_ready);

    pthread_mutex_lock(&mutex_lista_cpus);
    for(int i = 0; i < list_size(lista_cpus); i++){
        t_cpu* cpu = list_get(lista_cpus, i);
        if(cpu->socket > 0) close(cpu->socket);
        if(cpu->socket_interrupt > 0) close(cpu->socket_interrupt);
    }
    pthread_mutex_unlock(&mutex_lista_cpus);

    pthread_mutex_lock(&mutex_lista_ios);
    for(int i = 0; i < list_size(lista_ios); i++){
        t_io* io = list_get(lista_ios, i);
        if(io->socket > 0) close(io->socket);
    }
    pthread_mutex_unlock(&mutex_lista_ios);

    close(server_fd);
    close(socket_conexion);
    log_error(logger, "## Kernel Scheduler apagado de forma segura por BSOD.");
    exit(EXIT_FAILURE);
}

t_pcb* buscar_pcb_global(int pid){
    t_pcb* pcb = NULL;
    pthread_mutex_lock(&mutex_lista_procesos_global);
    if(lista_procesos_global != NULL){
        for(int i = 0; i < list_size(lista_procesos_global); i++){
            t_pcb* aux = list_get(lista_procesos_global, i);
            if(aux->PID == pid){ pcb = aux; break; }
        }
    }
    pthread_mutex_unlock(&mutex_lista_procesos_global);
    return pcb;
}

bool remover_pcb_de_bloqueados(int pid){
    bool removido = false;

    pthread_mutex_lock(&mutex_lista_blocked);
    for(int i = 0; i < list_size(lista_blocked); i++){
        t_pcb* aux = list_get(lista_blocked, i);
        if(aux->PID == pid){ list_remove(lista_blocked, i); removido = true; break; }
    }
    pthread_mutex_unlock(&mutex_lista_blocked);
    if(removido) return true;

    pthread_mutex_lock(&mutex_lista_susp_block);
    for(int i = 0; i < list_size(lista_susp_block); i++){
        t_pcb* aux = list_get(lista_susp_block, i);
        if(aux->PID == pid){ list_remove(lista_susp_block, i); removido = true; break; }
    }
    pthread_mutex_unlock(&mutex_lista_susp_block);

    return removido;
}

t_recurso* buscar_recurso(char* nombre_recurso){
    if(lista_recursos == NULL) return NULL;
    for(int i = 0; i < list_size(lista_recursos); i++){
        t_recurso* recursoX = list_get(lista_recursos,i);
        if(strcmp(recursoX->nombre, nombre_recurso) == 0) return recursoX;
    }
    return NULL;
}

t_io* buscar_struct_io(char* nombre_io){
    if(lista_ios == NULL) return NULL;
    for(int i = 0; i < list_size(lista_ios); i++){
        t_io* modulo_io = list_get(lista_ios, i);
        if(strcmp(modulo_io->nombre, nombre_io) == 0) return modulo_io;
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
    for(int i = 0; i < list_size(lista_cpus); i++){
        t_cpu* cpuX = list_get(lista_cpus, i);
        if(cpuX->socket == socket_des){
            cpu = cpuX;
            break;
        }
    }
    return cpu;
}

void mandar_mensaje_liberar_memoria(uint32_t pid){
    t_buffer* buffer = malloc(sizeof(t_buffer));
    buffer->size = sizeof(uint32_t);
    buffer->stream = malloc(buffer->size);

    memcpy(buffer->stream, &pid, sizeof(uint32_t));
    pthread_mutex_lock(&mutex_socket_kmem);
    empaquetar(buffer, socket_conexion, OPKM_FIN_PROC);
    pthread_mutex_unlock(&mutex_socket_kmem);
}

void aplicar_herencia_prioridad(t_recurso* recurso, t_pcb* pcb_bloqueado){
    t_pcb* pcb_x = recurso->duenio;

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
                io_actual->peticion_actual = sig_peticion;
                enviar_pid_y_parametro(io_actual->socket, OP_IO_SLEEP, sig_peticion->pcb->PID, (uint32_t)sig_peticion->unidades_de_trabajo);

            }else if(sig_peticion->tipo == PETICION_IO_STDIN){
                io_actual->peticion_actual = sig_peticion;
                enviar_pid_y_parametro(io_actual->socket, OP_IO_STDIN, sig_peticion->pcb->PID, (uint32_t)sig_peticion->tamanio);

            }else if(sig_peticion->tipo == PETICION_IO_STDOUT){
                t_pcb* pcb_stdout = sig_peticion->pcb;
                if(pcb_stdout->estado == SUSP_BLOCKED){
                    pcb_stdout->mem_op_pendiente = true;
                    pcb_stdout->mem_op_sentido = MEM_OP_LECTURA;
                    pcb_stdout->mem_op_direccion = sig_peticion->direccion_logica;
                    pcb_stdout->mem_op_tamanio = sig_peticion->tamanio;
                    pcb_stdout->mem_op_socket_io = io_actual->socket;
                    free(sig_peticion);
                    finalizar_operacion_io_y_ready(pcb_stdout->PID, pcb_stdout->block_seq);
                    desencolar_siguiente_peticion(io_actual);
                }else{
                    io_actual->peticion_actual = sig_peticion;
                    solicitar_lectura_memoria(sig_peticion->pcb->PID, sig_peticion->direccion_logica, sig_peticion->tamanio, OPKM_LECTURA_STDOUT);
                }
            }
        }else{
            io_actual->ocupada = false;
        }
    }
}

void solicitar_escritura_memoria(uint32_t pid, uint32_t dir_logica, int tamanio, void* datos){
    t_buffer* buffer_mem = malloc(sizeof(t_buffer));
    buffer_mem->size = sizeof(uint32_t) * 2 + sizeof(int) + tamanio;
    buffer_mem->stream = malloc(buffer_mem->size);

    int offset = 0;
    memcpy(buffer_mem->stream + offset, &pid, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer_mem->stream + offset, &dir_logica, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer_mem->stream + offset, &tamanio, sizeof(int));
    offset += sizeof(int);
    memcpy(buffer_mem->stream + offset, datos, tamanio);

    pthread_mutex_lock(&mutex_socket_kmem);
    empaquetar(buffer_mem, socket_conexion, OPKM_WRITE);
    pthread_mutex_unlock(&mutex_socket_kmem);
}

void solicitar_lectura_memoria(uint32_t pid, uint32_t dir_logica, int tamanio, int op_code_lectura){
    t_buffer* buffer_mem = malloc(sizeof(t_buffer));
    buffer_mem->size = sizeof(uint32_t) * 2 + sizeof(int);
    buffer_mem->stream = malloc(buffer_mem->size);

    int offset = 0;
    memcpy(buffer_mem->stream + offset, &pid, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer_mem->stream + offset, &dir_logica, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer_mem->stream + offset, &tamanio, sizeof(int));

    pthread_mutex_lock(&mutex_socket_kmem);
    empaquetar(buffer_mem, socket_conexion, op_code_lectura);
    pthread_mutex_unlock(&mutex_socket_kmem);
}

void enviar_pid_y_parametro(int socket_destino, int op_code, uint32_t pid, uint32_t parametro){
    t_buffer* buffer = malloc(sizeof(t_buffer));
    buffer->size = sizeof(uint32_t) + sizeof(uint32_t);
    buffer->stream = malloc(buffer->size);

    int offset = 0;
    memcpy(buffer->stream + offset, &pid, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer->stream + offset, &parametro, sizeof(uint32_t));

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

    pthread_mutex_lock(&mutex_socket_kmem);
    empaquetar(buffer_km, socket_conexion, OPKM_CREAR_SEGMENTO);
    pthread_mutex_unlock(&mutex_socket_kmem);
}

void solicitar_eliminacion_segmento(uint32_t pid, int id_segmento){
    t_buffer* buffer_km = malloc(sizeof(t_buffer));
    buffer_km->size = sizeof(uint32_t) + sizeof(int);
    buffer_km->stream = malloc(buffer_km->size);

    int offset = 0;
    memcpy(buffer_km->stream + offset, &pid, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer_km->stream + offset, &id_segmento, sizeof(int));

    pthread_mutex_lock(&mutex_socket_kmem);
    empaquetar(buffer_km, socket_conexion, OPKM_ELIMINAR_SEGMENTO);
    pthread_mutex_unlock(&mutex_socket_kmem);
}