#include "headers/planificacion.h"

const char* nombre_estado(Estado estado){
    switch(estado){
        case NEW:          return "NEW";
        case READY:        return "READY";
        case EXEC:         return "EXEC";
        case BLOCKED:      return "BLOCK";
        case SUSP_BLOCKED: return "SUSP. BLOCK";
        case SUSP_READY:   return "SUSP. READY";
        case EXIT:         return "EXIT";
        default:           return "DESCONOCIDO";
    }
}

void log_pasaje_a_exit(t_pcb* pcb){
    log_info(logger, "## (%d) Pasa del estado %s al estado EXIT", pcb->PID, nombre_estado(pcb->estado));
}

//------------------PLANIFICACIONES---------------------------

void gestionar_creacion_proceso(char* path_proceso, int prioridad){

    pthread_mutex_lock(&mutex_pid_counter);
    pid_counter++;
    int pid_asign=pid_counter;
    pthread_mutex_unlock(&mutex_pid_counter);

    t_pcb* pcb = malloc(sizeof(t_pcb));
    pcb->estado=NEW;
    pcb->PID=pid_asign;
    pcb->path=string_duplicate(path_proceso);
    pcb->prioridad = prioridad;
    pcb->prioridad_original = prioridad;
    pcb->momento_suspension = 0;
    pcb->mutex_esperado = NULL;
    pcb->block_seq = 0;
    pcb->alloc_pendiente = false;
    pcb->alloc_seg_id = 0;
    pcb->alloc_tam = 0;
    pcb->mem_op_pendiente = false;
    pcb->mem_op_sentido = MEM_OP_LECTURA;
    pcb->mem_op_direccion = 0;
    pcb->mem_op_tamanio = 0;
    pcb->mem_op_buffer = NULL;
    pcb->mem_op_socket_io = -1;
    pcb->block_seq_op_mem = 0;

    if(usa_cmn && (prioridad < 0 || prioridad >= nivel_cmn)){
        log_error(logger, "Se descarta la creacion: prioridad %d fuera del rango CMN (0..%d)",
                  prioridad, nivel_cmn-1);
        liberar_pcb(pcb);
        return;
    }

    pthread_mutex_lock(&mutex_lista_procesos_global);
    list_add(lista_procesos_global,pcb);
    pthread_mutex_unlock(&mutex_lista_procesos_global);

    log_info(logger, "## (%d) Se crea el proceso - Estado: NEW", pcb->PID);

    t_espera_kmem espera = { .resultado = 0 };
    sem_init(&espera.sem, 0, 0);

    pthread_mutex_lock(&mutex_init_proc_km);

    uint32_t length_path = strlen(path_proceso) + 1;
    uint32_t pid_u32 = (uint32_t) pid_asign;
    t_buffer* buffer = crear_buffer(sizeof(uint32_t)*2 + length_path);
    agregar_a_buffer(buffer, &pid_u32, sizeof(uint32_t));
    agregar_a_buffer(buffer, &length_path, sizeof(uint32_t));
    agregar_a_buffer(buffer, path_proceso, length_path);
    queue_push(cola_espera_init_proc, &espera);
    empaquetar(buffer, socket_conexion, OPKM_INIT_PROC);
    pthread_mutex_unlock(&mutex_init_proc_km);

    sem_wait(&espera.sem);
    int resultado = espera.resultado;
    sem_destroy(&espera.sem);

    if(resultado != 1){
        log_error(logger, "Kernel Memory rechazo la creacion del proceso %d", pcb->PID);
        log_pasaje_a_exit(pcb);
        pcb->estado = EXIT;
        pthread_mutex_lock(&mutex_lista_procesos_global);
        list_remove_element(lista_procesos_global, pcb);
        pthread_mutex_unlock(&mutex_lista_procesos_global);
        liberar_pcb(pcb);
        return;
    }

    pthread_mutex_lock(&mutex_cola_new);
    queue_push(cola_new,pcb);
    pthread_mutex_unlock(&mutex_cola_new);

    sem_post(&sem_procesos_en_new);
}

void* planificador_largo(){
    while(1){
        sem_wait(&sem_procesos_en_new);

        pthread_mutex_lock(&mutex_cola_new);
        t_pcb* pcb = queue_pop(cola_new);
        pthread_mutex_unlock(&mutex_cola_new);

        if (pcb == NULL) continue;

        pcb->estado = READY;
        log_info(logger, "## (%d) Pasa del estado NEW al estado READY", pcb->PID);

        encolar_en_ready(pcb, false);
    }

    return NULL;
}

void* planificador_corto(){
    if(algoritmo_planificacion == NULL){
        log_error(logger, "PLANIFICATION_ALGORITHM no definido");
        return NULL;
    }

    if(strcmp(algoritmo_planificacion,"FIFO")==0){
        fifo();
    }else if(strcmp(algoritmo_planificacion,"RR")==0){
        rr();
    }else if(strcmp(algoritmo_planificacion,"CMN")==0){
        cmn();
    }else{
        log_error(logger, "Algoritmo de planificacion desconocido: %s", algoritmo_planificacion);
    }
    return NULL;
}

//----------------------Plani mediano--------------------

void* controlar_suspension(void* arg) {
    t_args_suspension* args = (t_args_suspension*) arg;
    int pid_objetivo = args->pid;
    uint64_t seq_esperada = args->block_seq;
    free(args);

    usleep((useconds_t) tiempo_suspension * 1000);

    pthread_mutex_lock(&mutex_lista_blocked);
    t_pcb* pcb = NULL;
    int indice = -1;
    for(int i = 0; i < list_size(lista_blocked); i++){
        t_pcb* aux = list_get(lista_blocked, i);
        if(aux->PID == pid_objetivo){
            pcb = aux;
            indice = i;
            break;
        }
    }

    if (pcb == NULL || pcb->estado != BLOCKED || pcb->block_seq != seq_esperada) {
        pthread_mutex_unlock(&mutex_lista_blocked);
        return NULL;
    }

    list_remove(lista_blocked, indice);

    bool solo_esperaba_memoria = pcb->alloc_pendiente;

    pcb->estado = solo_esperaba_memoria ? SUSP_READY : SUSP_BLOCKED;
    pcb->momento_suspension = time(NULL);
    pthread_mutex_unlock(&mutex_lista_blocked);

    if(solo_esperaba_memoria){
        pthread_mutex_lock(&mutex_lista_susp_ready);
        list_add(lista_susp_ready, pcb);
        pthread_mutex_unlock(&mutex_lista_susp_ready);
        log_info(logger, "## (%d) Pasa del estado BLOCK al estado SUSP. READY", pcb->PID);
    }else{
        pthread_mutex_lock(&mutex_lista_susp_block);
        list_add(lista_susp_block, pcb);
        pthread_mutex_unlock(&mutex_lista_susp_block);
        log_info(logger, "## (%d) Pasa del estado BLOCK al estado SUSP. BLOCK", pcb->PID);
    }

    uint32_t pid_u32 = (uint32_t) pcb->PID;
    t_buffer* buffer = crear_buffer(sizeof(uint32_t));
    agregar_a_buffer(buffer, &pid_u32, sizeof(uint32_t));
    pthread_mutex_lock(&mutex_socket_kmem);
    empaquetar(buffer, socket_conexion, OPKM_SUSPEND_PROC);
    pthread_mutex_unlock(&mutex_socket_kmem);

    sem_post(&sem_eventos_memoria);

    return NULL;
}

int pedir_alloc_pendiente(t_pcb* pcb){
    t_espera_kmem espera = { .resultado = 0 };
    sem_init(&espera.sem, 0, 0);

    pthread_mutex_lock(&mutex_mem_alloc_km);
    queue_push(cola_espera_alloc, &espera);
    solicitar_creacion_segmento((uint32_t)pcb->PID, pcb->alloc_seg_id, pcb->alloc_tam);
    pthread_mutex_unlock(&mutex_mem_alloc_km);

    sem_wait(&espera.sem);
    int resultado = espera.resultado;
    sem_destroy(&espera.sem);

    return resultado;
}

void bloquear_esperando_memoria(t_pcb* pcb){
    pcb->estado = BLOCKED;

    pthread_mutex_lock(&mutex_lista_blocked);
    uint64_t seq = ++pcb->block_seq;
    list_add(lista_blocked, pcb);
    pthread_mutex_unlock(&mutex_lista_blocked);

    lanzar_timer_suspension(pcb->PID, seq);
}

void finalizar_por_pedido_invalido(t_pcb* pcb){
    pthread_mutex_lock(&mutex_lista_espera_memoria);
    list_remove_element(lista_espera_memoria, pcb);
    pthread_mutex_unlock(&mutex_lista_espera_memoria);
    pcb->alloc_pendiente = false;

    log_error(logger, "## (%d) Kernel Memory rechazo la creacion del segmento (pedido invalido)", pcb->PID);
    log_pasaje_a_exit(pcb);
    pcb->estado = EXIT;
    log_info(logger, "## (%d) finalizó su ejecución con motivo de ERROR_MEMORIA", pcb->PID);
    mandar_mensaje_liberar_memoria(pcb->PID);

    pthread_mutex_lock(&mutex_lista_procesos_global);
    list_remove_element(lista_procesos_global, pcb);
    pthread_mutex_unlock(&mutex_lista_procesos_global);
    liberar_pcb(pcb);
}

void evaluar_des_suspension(){
    t_list* candidatos = list_create();

    pthread_mutex_lock(&mutex_lista_susp_ready);
    list_add_all(candidatos, lista_susp_ready);
    pthread_mutex_unlock(&mutex_lista_susp_ready);

    list_sort(candidatos, ordenar_por_prioridad_y_tiempo);

    for (int i = 0; i < list_size(candidatos); i++) {
        t_pcb* pcb = list_get(candidatos, i);

        pthread_mutex_lock(&mutex_espacio_km);

        uint32_t pid_u32 = (uint32_t) pcb->PID;
        t_buffer* buffer = crear_buffer(sizeof(uint32_t));
        agregar_a_buffer(buffer, &pid_u32, sizeof(uint32_t));
        empaquetar(buffer, socket_conexion, OPKM_CHECK_ESPACIO_LIBRE);

        sem_wait(&sem_respuesta_espacio);
        int respuesta = respuesta_espacio_global;
        pthread_mutex_unlock(&mutex_espacio_km);

        if (respuesta == OPKM_ESPACIO_DISPONIBLE) {

            pthread_mutex_lock(&mutex_lista_susp_ready);
            bool seguia = false;
            for(int j = 0; j < list_size(lista_susp_ready); j++){
                if(list_get(lista_susp_ready, j) == pcb){
                    list_remove(lista_susp_ready, j);
                    seguia = true;
                    break;
                }
            }
            pthread_mutex_unlock(&mutex_lista_susp_ready);

            if(!seguia) continue;

            if(pcb->alloc_pendiente){
                int res_alloc = pedir_alloc_pendiente(pcb);

                if(res_alloc == 1){
                    pthread_mutex_lock(&mutex_lista_espera_memoria);
                    list_remove_element(lista_espera_memoria, pcb);
                    pthread_mutex_unlock(&mutex_lista_espera_memoria);
                    pcb->alloc_pendiente = false;

                }else if(res_alloc == 2 || res_alloc == 3){
                    log_info(logger, "## (%d) Pasa del estado SUSP. READY al estado BLOCK (sigue esperando memoria)", pcb->PID);
                    bloquear_esperando_memoria(pcb);
                    continue;

                }else{
                    finalizar_por_pedido_invalido(pcb);
                    continue;
                }
            }

            pcb->estado = READY;
            log_info(logger, "## (%d) Pasa del estado SUSP. READY al estado READY", pcb->PID);

            if(pcb->mem_op_pendiente){
                if(pcb->mem_op_sentido == MEM_OP_ESCRITURA){
                    pcb->block_seq_op_mem = pcb->block_seq;
                    solicitar_escritura_memoria(pcb->PID, pcb->mem_op_direccion, pcb->mem_op_tamanio, pcb->mem_op_buffer);
                    free(pcb->mem_op_buffer);
                    pcb->mem_op_buffer = NULL;
                }else{
                    solicitar_lectura_memoria(pcb->PID, pcb->mem_op_direccion, pcb->mem_op_tamanio, OPKM_LECTURA_STDOUT);
                }
                pcb->mem_op_pendiente = false;
            }

            encolar_en_ready(pcb, false);
        }
    }
    list_destroy(candidatos);
}

void reintentar_allocs_pendientes(void){
    t_list* candidatos = list_create();

    pthread_mutex_lock(&mutex_lista_espera_memoria);
    list_add_all(candidatos, lista_espera_memoria);
    pthread_mutex_unlock(&mutex_lista_espera_memoria);

    if(list_is_empty(candidatos)){
        list_destroy(candidatos);
        return;
    }

    list_sort(candidatos, ordenar_por_prioridad_y_tiempo);

    for(int i = 0; i < list_size(candidatos); i++){
        t_pcb* pcb = list_get(candidatos, i);
        if(!pcb->alloc_pendiente) continue;

        if(pcb->estado != BLOCKED) continue;

        int resultado = pedir_alloc_pendiente(pcb);

        if(resultado == 2 || resultado == 3) continue;

        if(resultado == 1){
            pthread_mutex_lock(&mutex_lista_espera_memoria);
            list_remove_element(lista_espera_memoria, pcb);
            pthread_mutex_unlock(&mutex_lista_espera_memoria);
            pcb->alloc_pendiente = false;

            if(remover_pcb_de_bloqueados(pcb->PID)){
                pcb->estado = READY;
                log_info(logger, "## (%d) Pasa del estado BLOCK al estado READY", pcb->PID);
                encolar_en_ready(pcb, false);
            }
        }else{
            remover_pcb_de_bloqueados(pcb->PID);
            finalizar_por_pedido_invalido(pcb);
        }
    }

    list_destroy(candidatos);
}

void* planificador_mediano(){
    log_info(logger, "Planificador de Mediano Plazo iniciado.");
    while (1) {
        sem_wait(&sem_eventos_memoria);

        reintentar_allocs_pendientes();

        pthread_mutex_lock(&mutex_lista_susp_ready);
        bool hay_suspendidos = !list_is_empty(lista_susp_ready);
        pthread_mutex_unlock(&mutex_lista_susp_ready);

        if (hay_suspendidos) {
            evaluar_des_suspension();
        }
    }
    return NULL;
}

// -------------------- PLANI-CORTO-ALGORITMOS -----------------------

void fifo(){
    while(1){
        sem_wait(&sem_procesos_en_ready);
        sem_wait(&cpus_libres);
        esperar_planificacion_habilitada();

        t_cpu* cpu = elegir_cpu_libre();
        if(!cpu){
            sem_post(&sem_procesos_en_ready);
            sem_post(&cpus_libres);
            usleep(1000);
            continue;
        }

        pthread_mutex_lock(&mutex_cola_ready);
        t_pcb* pcb = queue_pop(cola_ready);
        pthread_mutex_unlock(&mutex_cola_ready);

        if(pcb == NULL){
            liberar_cpu(cpu);
            sem_post(&sem_procesos_en_ready);
            continue;
        }
        mandar_proc_a_cpu(pcb,cpu);
    }
}

void rr(){
    while(1){
        sem_wait(&sem_procesos_en_ready);
        sem_wait(&cpus_libres);
        esperar_planificacion_habilitada();

        t_cpu* cpu = elegir_cpu_libre();
        if(!cpu){
            sem_post(&sem_procesos_en_ready);
            sem_post(&cpus_libres);
            usleep(1000);
            continue;
        }

        pthread_mutex_lock(&mutex_cola_ready);
        t_pcb* pcb = queue_pop(cola_ready);
        pthread_mutex_unlock(&mutex_cola_ready);

        if(pcb == NULL){
            liberar_cpu(cpu);
            sem_post(&sem_procesos_en_ready);
            continue;
        }

        mandar_proc_a_cpu(pcb,cpu);

        t_args_timer* args = malloc(sizeof(t_args_timer));
        args->cpu = cpu;
        args->pid = pcb->PID;
        pthread_mutex_lock(&mutex_lista_cpus);
        args->generacion = cpu->generacion;
        pthread_mutex_unlock(&mutex_lista_cpus);

        pthread_t hilo_quantum;
        pthread_create(&hilo_quantum,NULL,correr_quantum,args);
        pthread_detach(hilo_quantum);
    }
}

void cmn(){
    while (1) {
        sem_wait(&sem_procesos_en_ready);
        sem_wait(&cpus_libres);
        esperar_planificacion_habilitada();

        int nivel = -1;
        t_pcb* pcb = obtener_proc_mayor_prioridad(&nivel);

        if (pcb == NULL) {
            sem_post(&sem_procesos_en_ready);
            sem_post(&cpus_libres);
            usleep(1000);
            continue;
        }

        t_cpu* cpu = elegir_cpu_libre();
        if (cpu == NULL) {
            encolar_en_ready(pcb, true);
            sem_post(&cpus_libres);
            usleep(1000);
            continue;
        }

        mandar_proc_a_cpu(pcb, cpu);

        intentar_desalojo_por_prioridad(pcb);

        if (nivel >= 0 && nivel < nivel_cmn &&
            algoritmos_colas[nivel] != NULL &&
            strcmp(algoritmos_colas[nivel], "RR") == 0) {

            t_args_timer* args = malloc(sizeof(t_args_timer));
            args->cpu = cpu;
            args->pid = pcb->PID;
            pthread_mutex_lock(&mutex_lista_cpus);
            args->generacion = cpu->generacion;
            pthread_mutex_unlock(&mutex_lista_cpus);

            pthread_t hilo_quantum;
            pthread_create(&hilo_quantum, NULL, correr_quantum, args);
            pthread_detach(hilo_quantum);
        }
    }
}

// --------------- AUXILIARES --------------------------

t_cpu* elegir_cpu_libre(){
    t_cpu* cpu_elegido = NULL;

    pthread_mutex_lock(&mutex_lista_cpus);
    for(int i=0; i< list_size(lista_cpus); i++){
        t_cpu* cpu = list_get(lista_cpus,i);
        if(cpu->conectada && !cpu->ocupada){
            cpu_elegido = cpu;
            cpu->ocupada = true;
            break;
        }
    }
    pthread_mutex_unlock(&mutex_lista_cpus);
    return cpu_elegido;
}

void mandar_proc_a_cpu(t_pcb* pcb, t_cpu* cpu){
    pthread_mutex_lock(&mutex_lista_cpus);
    cpu->pcb_actual = pcb;
    cpu->ocupada = true;
    cpu->motivo_interrupcion = INT_NINGUNA;
    cpu->en_espera_kmem = false;
    cpu->generacion++;
    int socket_dispatch = cpu->socket;
    pthread_mutex_unlock(&mutex_lista_cpus);

    if(pcb->estado != EXEC){
        log_info(logger, "## (%d) Pasa del estado READY al estado EXEC", pcb->PID);
    }
    pcb->estado = EXEC;

    uint32_t pid_u32 = (uint32_t) pcb->PID;
    t_buffer* buffer = crear_buffer(sizeof(uint32_t));
    agregar_a_buffer(buffer, &pid_u32, sizeof(uint32_t));
    empaquetar(buffer, socket_dispatch, OP_DISPATCH_PROCESO);
}

void* correr_quantum(void* arg){
    t_args_timer* args = (t_args_timer*)arg;
    usleep((useconds_t)quantum_rr * 1000);
    pthread_mutex_lock(&mutex_lista_cpus);
    bool sigue = args->cpu->conectada &&
                 args->cpu->ocupada &&
                 args->cpu->generacion == args->generacion &&
                 args->cpu->pcb_actual != NULL &&
                 args->cpu->pcb_actual->PID == args->pid &&
                 args->cpu->motivo_interrupcion == INT_NINGUNA;
    if (sigue) {
        args->cpu->motivo_interrupcion = INT_FIN_QUANTUM;
    }
    pthread_mutex_unlock(&mutex_lista_cpus);

    if(sigue){
        enviar_interrupcion(args->cpu, INT_FIN_QUANTUM);
    }
    free(args);
    return NULL;
}

bool intentar_desalojo_por_prioridad(t_pcb* pcb_entrante){
    if (desalojo_colas == NULL || strcmp(desalojo_colas, "TRUE") != 0) return false;
    if (!usa_cmn) return false;
    if (pcb_entrante == NULL) return false;

    t_pcb* mas_prioritario_en_ready = NULL;
    pthread_mutex_lock(&mutex_cola_ready);
    for(int i = 0; i < nivel_cmn; i++){
        if(!queue_is_empty(colas_multinivel[i])){
            mas_prioritario_en_ready = list_get(colas_multinivel[i]->elements, 0);
            break;
        }
    }
    pthread_mutex_unlock(&mutex_cola_ready);

    if(mas_prioritario_en_ready == NULL) return false;

    t_cpu* cpu_a_desalojar = NULL;
    t_pcb* desalojado = NULL;
    int peor_prioridad = mas_prioritario_en_ready->prioridad;

    pthread_mutex_lock(&mutex_lista_cpus);
    for (int i = 0; i < list_size(lista_cpus); i++){
        t_cpu* cpu = list_get(lista_cpus, i);
        if (cpu->conectada && cpu->ocupada && cpu->pcb_actual != NULL &&
            cpu->motivo_interrupcion == INT_NINGUNA){
            if (cpu->pcb_actual->prioridad > peor_prioridad) {
                peor_prioridad   = cpu->pcb_actual->prioridad;
                cpu_a_desalojar  = cpu;
                desalojado       = cpu->pcb_actual;
            }
        }
    }
    if (cpu_a_desalojar != NULL) {
        cpu_a_desalojar->motivo_interrupcion = INT_DESALOJO_PRIORIDAD;
    }
    pthread_mutex_unlock(&mutex_lista_cpus);

    if (cpu_a_desalojar == NULL) return false;

    log_info(logger, "## (%d) Prioridad: %d - Desalojado por cola más prioritaria por el proceso %d con prioridad %d",
             desalojado->PID, desalojado->prioridad,
             mas_prioritario_en_ready->PID, mas_prioritario_en_ready->prioridad);

    enviar_interrupcion(cpu_a_desalojar, INT_DESALOJO_PRIORIDAD);
    return true;
}

t_pcb* obtener_proc_mayor_prioridad(int* nivel_out){
    pthread_mutex_lock(&mutex_cola_ready);
    for (int i = 0; i < nivel_cmn; i++){
        if(!queue_is_empty(colas_multinivel[i])){
            *nivel_out = i;
            t_pcb* pcb = queue_pop(colas_multinivel[i]);
            pthread_mutex_unlock(&mutex_cola_ready);
            return pcb;
        }
    }
    pthread_mutex_unlock(&mutex_cola_ready);
    return NULL;
}

bool ordenar_por_prioridad_y_tiempo(void* a, void* b){
    t_pcb* pcb1 = (t_pcb*)a;
    t_pcb* pcb2 = (t_pcb*)b;

    if (pcb1->prioridad != pcb2->prioridad) {
        return pcb1->prioridad < pcb2->prioridad;
    }
    return pcb1->momento_suspension < pcb2->momento_suspension;
}

void ejecutar_compactacion(void){
    log_info(logger, "## Inicio de compactación");
    pausar_planificacion();

    int cpus_a_esperar = 0;
    pthread_mutex_lock(&mutex_lista_cpus);
    for (int i = 0; i < list_size(lista_cpus); i++){
        t_cpu* cpu = list_get(lista_cpus, i);
        if (cpu->conectada && cpu->ocupada && cpu->pcb_actual != NULL && !cpu->en_espera_kmem) {
            cpus_a_esperar++;
        }
    }
    pthread_mutex_unlock(&mutex_lista_cpus);

    pthread_mutex_lock(&mutex_lista_cpus);
    for (int i = 0; i < list_size(lista_cpus); i++){
        t_cpu* cpu = list_get(lista_cpus, i);
        if (cpu->conectada && cpu->ocupada && cpu->pcb_actual != NULL && cpu->en_espera_kmem) {
            log_info(logger, "## CPU %d en espera de Kernel Memory: se excluye de la compactacion", cpu->cpu_id);
            continue;
        }
        if (cpu->conectada && cpu->ocupada && cpu->pcb_actual != NULL && !cpu->en_espera_kmem) {
            cpu->motivo_interrupcion = INT_COMPACTACION;
            uint32_t pid = (uint32_t) cpu->pcb_actual->PID;
            if(cpu->socket_interrupt > 0){
                t_buffer* buf = crear_buffer(sizeof(uint32_t));
                agregar_a_buffer(buf, &pid, sizeof(uint32_t));
                empaquetar(buf, cpu->socket_interrupt, OP_INTERRUPT_FIN_QUANTUM);
            }else{
                log_error(logger, "CPU %d sin canal de interrupt: no se puede desalojar", cpu->cpu_id);
                cpus_a_esperar--;
            }
        }
    }
    pthread_mutex_unlock(&mutex_lista_cpus);

    for(int i = 0; i < cpus_a_esperar; i++) sem_wait(&sem_desalojo_cpus);

    t_buffer* ok = crear_buffer(0);
    pthread_mutex_lock(&mutex_socket_kmem);
    empaquetar(ok, socket_conexion, OPKM_COMPACTAR_OK);
    pthread_mutex_unlock(&mutex_socket_kmem);
}

void finalizar_operacion_io_y_ready(uint32_t pid, uint64_t seq_esperada){
    t_pcb* pcb = buscar_pcb_global((int)pid);

    if(pcb == NULL){
        log_error(logger, "## Fin de IO para PID %u pero no se encontro el proceso", pid);
        return;
    }

    if(pcb->block_seq != seq_esperada){
        log_warning(logger,
            "## (%d) Descartada confirmacion de IO/memoria obsoleta (seq %lu, esperaba %lu)",
            pcb->PID, (unsigned long)seq_esperada, (unsigned long)pcb->block_seq);
        return;
    }

    if(pcb->estado == BLOCKED){
        remover_pcb_de_bloqueados(pcb->PID);
        pcb->estado = READY;
        log_info(logger, "## (%d) Pasa del estado BLOCK al estado READY", pcb->PID);
        log_info(logger, "## (%d) finalizó IO y pasa a READY", pcb->PID);
        encolar_en_ready(pcb, false);

    }else if(pcb->estado == SUSP_BLOCKED){
        remover_pcb_de_bloqueados(pcb->PID);
        pcb->estado = SUSP_READY;
        pcb->momento_suspension = time(NULL);
        log_info(logger, "## (%d) Pasa del estado SUSP. BLOCK al estado SUSP. READY", pcb->PID);
        log_info(logger, "## (%d) finalizó IO y pasa a SUSP. READY", pcb->PID);

        pthread_mutex_lock(&mutex_lista_susp_ready);
        list_add(lista_susp_ready, pcb);
        pthread_mutex_unlock(&mutex_lista_susp_ready);

        sem_post(&sem_eventos_memoria);
    }else{
        log_warning(logger, "## Fin de IO para PID %d en estado inesperado (%d)", pcb->PID, pcb->estado);
    }
}

void encolar_en_ready(t_pcb* pcb, bool al_frente){
    pthread_mutex_lock(&mutex_cola_ready);
    if(usa_cmn){
        if(pcb->prioridad < 0 || pcb->prioridad >= nivel_cmn){
            pthread_mutex_unlock(&mutex_cola_ready);
            log_error(logger, "## (%d) Prioridad %d fuera de rango CMN", pcb->PID, pcb->prioridad);
            return;
        }
        if(al_frente) list_add_in_index(colas_multinivel[pcb->prioridad]->elements, 0, pcb);
        else          queue_push(colas_multinivel[pcb->prioridad], pcb);
    }else{
        if(al_frente) list_add_in_index(cola_ready->elements, 0, pcb);
        else          queue_push(cola_ready, pcb);
    }
    pthread_mutex_unlock(&mutex_cola_ready);
    sem_post(&sem_procesos_en_ready);

    intentar_desalojo_por_prioridad(pcb);
}

void liberar_pcb(t_pcb* pcb){
    if(pcb == NULL) return;
    if(pcb->path) free(pcb->path);
    if(pcb->mutex_esperado) free(pcb->mutex_esperado);
    if(pcb->mem_op_buffer) free(pcb->mem_op_buffer);
    free(pcb);
}

void lanzar_timer_suspension(int pid, uint64_t block_seq){
    pthread_t hilo_timer;
    t_args_suspension* args = malloc(sizeof(t_args_suspension));
    args->pid = pid;
    args->block_seq = block_seq;
    pthread_create(&hilo_timer, NULL, controlar_suspension, args);
    pthread_detach(hilo_timer);
}

void pausar_planificacion(void){
    pthread_mutex_lock(&mutex_gate_planificacion);
    planificacion_pausada = true;
    pthread_mutex_unlock(&mutex_gate_planificacion);
}

void reanudar_planificacion(void){
    pthread_mutex_lock(&mutex_gate_planificacion);
    planificacion_pausada = false;
    pthread_cond_broadcast(&cond_gate_planificacion);
    pthread_mutex_unlock(&mutex_gate_planificacion);
}

void esperar_planificacion_habilitada(void){
    pthread_mutex_lock(&mutex_gate_planificacion);
    while(planificacion_pausada){
        pthread_cond_wait(&cond_gate_planificacion, &mutex_gate_planificacion);
    }
    pthread_mutex_unlock(&mutex_gate_planificacion);
}

void reubicar_en_ready_por_prioridad(t_pcb* pcb, int prioridad_vieja){
    if(!usa_cmn) return;
    if(prioridad_vieja == pcb->prioridad) return;
    if(prioridad_vieja < 0 || prioridad_vieja >= nivel_cmn) return;

    pthread_mutex_lock(&mutex_cola_ready);
    t_list* origen = colas_multinivel[prioridad_vieja]->elements;
    bool encontrado = false;
    for(int i = 0; i < list_size(origen); i++){
        if(list_get(origen, i) == pcb){
            list_remove(origen, i);
            encontrado = true;
            break;
        }
    }
    if(encontrado && pcb->prioridad >= 0 && pcb->prioridad < nivel_cmn){
        queue_push(colas_multinivel[pcb->prioridad], pcb);
    }
    pthread_mutex_unlock(&mutex_cola_ready);
}

