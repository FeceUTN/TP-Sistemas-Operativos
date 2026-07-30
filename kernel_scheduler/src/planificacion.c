#include "headers/planificacion.h"

//------------------PLANIFICACIONES---------------------------

// empiezo con el tratamiento de la syscall de creacion de procesos

void gestionar_creacion_proceso(char* path_proceso, int prioridad){

    pthread_mutex_lock(&mutex_pid_counter);
    pid_counter++; // lo pongo asi por la concurrencia
    int pid_asign=pid_counter;
    pthread_mutex_unlock(&mutex_pid_counter);

    t_pcb* pcb = malloc(sizeof(t_pcb));
    pcb->estado=NEW;
    pcb->PID=pid_asign;
    pcb->path=string_duplicate(path_proceso); //rev
    pcb->prioridad = prioridad;
    //y resto de elementos (si hay)

    pthread_mutex_lock(&mutex_lista_procesos_global);
    list_add(lista_procesos_global,pcb);
    pthread_mutex_unlock(&mutex_lista_procesos_global);

    log_info(logger, "## (%d) Se crea el proceso - Estado: NEW", pcb->PID);

    t_buffer* buffer = malloc(sizeof(t_buffer));
    int length_path = strlen(path_proceso) + 1;
    buffer->size = sizeof(uint32_t) + sizeof(int) + length_path;
    buffer->stream = malloc(buffer->size);

    int offset = 0;
    memcpy(buffer->stream + offset, &pid_asign, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer->stream + offset, &length_path, sizeof(int));
    offset += sizeof(int);
    memcpy(buffer->stream + offset, path_proceso, length_path);

    pthread_mutex_lock(&mutex_init_proc_km);
    empaquetar(buffer, socket_conexion, OPKM_INIT_PROC);
    sem_wait(&sem_respuesta_init_proc);
    pthread_mutex_unlock(&mutex_init_proc_km); 

    if(respuesta_init_proc != 1){
        log_error(logger, "Kernel Memory rechazó la creación del proceso %d", pcb->PID);
        free(pcb->path);
        free(pcb);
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

        pthread_mutex_lock(&mutex_cola_ready);
        if (nivel_cmn > 0) {
            int nivel = pcb->prioridad;
            if (nivel < 0 || nivel >= nivel_cmn) {
                log_error(logger, "## (%d) Prioridad %d fuera de rango CMN, descartando", pcb->PID, nivel);
                pthread_mutex_unlock(&mutex_cola_ready);
                free(pcb->path);
                free(pcb);
                continue;   
            }
            queue_push(colas_multinivel[pcb->prioridad], pcb);
        
        } else {
            queue_push(cola_ready, pcb);
        }
        pthread_mutex_unlock(&mutex_cola_ready);
        sem_post(&sem_procesos_en_ready);
    }

    return NULL;
}

void* planificador_corto(){
    char* algoritmo = config_get_string_value(config, "PLANIFICATION_ALGORITHM");

    if(strcmp(algoritmo,"FIFO")==0){
        fifo();
    }else if(strcmp(algoritmo,"RR")==0){
        rr();
    }else if(strcmp(algoritmo,"CMN")==0){
        cmn();
    }else{
        //log error de alg desconocido
    }
    return NULL;
}

//----------------------PLani mediano funciones--------------------

void* controlar_suspension(void* arg) {
    uint32_t pid_objetivo = *(uint32_t*)arg;
    free(arg);

    usleep(tiempo_suspension * 1000);

    pthread_mutex_lock(&mutex_lista_blocked);
    t_pcb* pcb = NULL;
    for(int i = 0; i < list_size(lista_blocked); i++){
        t_pcb* aux = list_get(lista_blocked, i);
        if(aux->PID == pid_objetivo){
            pcb = aux;
            list_remove(lista_blocked, i); 
            break;
        }
    }

    if (pcb != NULL && pcb->estado == BLOCKED) {
        pthread_mutex_unlock(&mutex_lista_blocked);
        pcb->estado = SUSP_BLOCKED;
        pcb->momento_suspension = time(NULL);

        pthread_mutex_lock(&mutex_lista_susp_block);
        list_add(lista_susp_block, pcb);
        pthread_mutex_unlock(&mutex_lista_susp_block);

        log_info(logger, "## (%d) Pasa del estado BLOCKED al estado SUSP_BLOCKED", pcb->PID);

        t_buffer* buffer = malloc(sizeof(t_buffer));
        buffer->size = sizeof(uint32_t);
        buffer->stream = malloc(buffer->size);
        memcpy(buffer->stream, &(pcb->PID), sizeof(uint32_t));
        empaquetar(buffer, socket_conexion, OPKM_SUSPEND_PROC);
        
    } else {
        pthread_mutex_unlock(&mutex_lista_blocked);
    }

    return NULL;
}

void evaluar_des_suspension(){
    t_list* candidatos = list_create();
    
    pthread_mutex_lock(&mutex_lista_susp_ready);
    list_add_all(candidatos, lista_susp_ready);
    pthread_mutex_unlock(&mutex_lista_susp_ready);

    list_sort(candidatos, ordenar_por_prioridad_y_tiempo);

    for (int i = 0; i < list_size(candidatos); i++) {
        t_pcb* pcb = list_get(candidatos, i);

        t_buffer* buffer = malloc(sizeof(t_buffer));
        buffer->size = sizeof(uint32_t);
        buffer->stream = malloc(buffer->size);
        memcpy(buffer->stream, &(pcb->PID), sizeof(uint32_t));
        empaquetar(buffer, socket_conexion, OPKM_CHECK_ESPACIO_LIBRE);

        sem_wait(&sem_respuesta_espacio);

        if (respuesta_espacio_global == OPKM_ESPACIO_DISPONIBLE) {
            
            pthread_mutex_lock(&mutex_lista_susp_ready);
            for(int j = 0; j < list_size(lista_susp_ready); j++){
                t_pcb* aux = list_get(lista_susp_ready, j);
                if(aux->PID == pcb->PID){
                    list_remove(lista_susp_ready, j);
                    break;
                }
            }
            pthread_mutex_unlock(&mutex_lista_susp_ready);

            pcb->estado = READY;
            log_info(logger, "## (%d) Pasa del estado SUSP_READY al estado READY", pcb->PID); // LOG OBLIGATORIO

            pthread_mutex_lock(&mutex_cola_ready);
            if (nivel_cmn > 0) {
                queue_push(colas_multinivel[pcb->prioridad], pcb); 
            } else {
                queue_push(cola_ready, pcb);
            }
            pthread_mutex_unlock(&mutex_cola_ready);
            
            sem_post(&sem_procesos_en_ready);
        }
    }
    list_destroy(candidatos);
}

void* planificador_mediano(){
    log_info(logger, "Planificador de Mediano Plazo iniciado.");
    while (1) {
        sem_wait(&sem_eventos_memoria);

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
        pthread_mutex_lock(&mutex_planificacion_frenada);
        pthread_mutex_unlock(&mutex_planificacion_frenada);
        sem_wait(&sem_procesos_en_ready);
        sem_wait(&cpus_libres);

        pthread_mutex_lock(&mutex_cola_ready);
        if(queue_is_empty(cola_ready)){
            sem_post(&sem_procesos_en_ready);
            sem_post(&cpus_libres);
            pthread_mutex_unlock(&mutex_cola_ready);
            continue;
        }
        t_pcb* pcb = queue_peek(cola_ready);
        pthread_mutex_unlock(&mutex_cola_ready);

        t_cpu* cpu = elegir_cpu_libre();
        if(!cpu){
            // devolver semaforos por desconexion o no libres
            sem_post(&sem_procesos_en_ready);
            sem_post(&cpus_libres);
            continue;
        }
        pthread_mutex_lock(&mutex_cola_ready);
        pcb = queue_pop(cola_ready);
        pthread_mutex_unlock(&mutex_cola_ready);
        mandar_proc_a_cpu(pcb,cpu);
    }
}

void rr(){
    while(1){
        pthread_mutex_lock(&mutex_planificacion_frenada);
        pthread_mutex_unlock(&mutex_planificacion_frenada);
        sem_wait(&sem_procesos_en_ready);
        sem_wait(&cpus_libres);

        pthread_mutex_lock(&mutex_cola_ready);
        if(queue_is_empty(cola_ready)){
            sem_post(&sem_procesos_en_ready);
            sem_post(&cpus_libres);
            pthread_mutex_unlock(&mutex_cola_ready);
            continue;
        }
        t_pcb* pcb = queue_peek(cola_ready);
        pthread_mutex_unlock(&mutex_cola_ready);

        t_cpu* cpu = elegir_cpu_libre();
        if(!cpu){
            sem_post(&sem_procesos_en_ready);
            sem_post(&cpus_libres);
            continue;
        }
        pthread_mutex_lock(&mutex_cola_ready);
        pcb = queue_pop(cola_ready);
        pthread_mutex_unlock(&mutex_cola_ready);

        mandar_proc_a_cpu(pcb,cpu);

        // quantum ?
        t_args_timer* args = malloc(sizeof(t_args_timer));
        args->cpu = cpu;
        args->pid= pcb->PID;

        pthread_t hilo_quantum;
        pthread_create(&hilo_quantum,NULL,correr_quantum,args);
        pthread_detach(hilo_quantum);

    }
}

void cmn(){
    char** algoritmo_cmn = config_get_array_value(config, "QUEUES_ALGORITHMS");
    while (1) {
        pthread_mutex_lock(&mutex_planificacion_frenada);
        pthread_mutex_unlock(&mutex_planificacion_frenada);
        sem_wait(&sem_procesos_en_ready);
        sem_wait(&cpus_libres);
 
        int nivel = -1;
        t_pcb* pcb = obtener_proc_mayor_prioridad(&nivel);
 
        if (pcb == NULL) {
            sem_post(&cpus_libres);
            continue;
        }
        
        intentar_desalojo_por_prioridad(pcb);
 
        t_cpu* cpu = elegir_cpu_libre();
        if (cpu == NULL) {
            pthread_mutex_lock(&mutex_cola_ready);
            list_add_in_index(colas_multinivel[pcb->prioridad]->elements, 0, pcb); 
            pthread_mutex_unlock(&mutex_cola_ready);
            continue;
        }
 
        mandar_proc_a_cpu(pcb, cpu);
 
        if (nivel < nivel_cmn && algoritmo_cmn[nivel] != NULL && strcmp(algoritmo_cmn[nivel], "RR") == 0) {
 
            t_args_timer* args = malloc(sizeof(t_args_timer));
            args->cpu = cpu;
            args->pid = pcb->PID;
 
            pthread_t hilo_quantum;
            pthread_create(&hilo_quantum, NULL, correr_quantum, args);
            pthread_detach(hilo_quantum);
        }
    }
}

// --------------- AUXILIARES --------------------------

t_cpu* elegir_cpu_libre(){
    if(lista_cpus == NULL || list_is_empty(lista_cpus)){
        return NULL;
    }
    t_cpu* cpu_elegido = NULL;

    pthread_mutex_lock(&mutex_lista_cpus);
    for(int i=0; i< list_size(lista_cpus); i++){
        t_cpu* cpu = list_get(lista_cpus,i);
        if(!cpu->ocupada){
            cpu_elegido = cpu;
            cpu->ocupada = true;
            break;
        }
    }
    pthread_mutex_unlock(&mutex_lista_cpus);
    return cpu_elegido;
}

void mandar_proc_a_cpu(t_pcb* pcb, t_cpu* cpu){
    cpu->pcb_actual=pcb;
    pcb->estado = EXEC;
    log_info(logger, "## (%d) Pasa del estado READY al estado EXEC", pcb->PID);

    t_buffer* buffer = malloc(sizeof(t_buffer));
    buffer->size = sizeof(uint32_t);
    buffer->stream = malloc(buffer->size);
    memcpy(buffer->stream, &(pcb->PID),sizeof(uint32_t));
    empaquetar(buffer,cpu->socket,OP_DISPATCH_PROCESO);
}

void* correr_quantum(void* arg){
    t_args_timer* args = (t_args_timer*)arg;
    usleep(quantum_rr * 1000);
    if(args->cpu->pcb_actual !=NULL && args->cpu->pcb_actual->PID == args->pid){ //sigue el mismo proceso
        t_buffer* buffer = malloc(sizeof(t_buffer));
        buffer->size=sizeof(uint32_t);
        buffer->stream=malloc(buffer->size);
        memcpy(buffer->stream,&(args->pid),sizeof(uint32_t));
        empaquetar(buffer,args->cpu->socket_interrupt,OPCPU_INTERRUPT_PROC);
    } 
    free(args);
    return NULL;
}

bool intentar_desalojo_por_prioridad(t_pcb* pcb_entrante){
    if (desalojo_colas == NULL || strcmp(desalojo_colas, "TRUE") != 0) {
        return false;
    }

    if(pcb_entrante == NULL) return false;
    t_cpu* cpu_a_desalojar = NULL;
    int prioridad_mas_baja = pcb_entrante->prioridad;

    for (int i = 0; i < list_size(lista_cpus); i++){
        t_cpu* cpu = list_get(lista_cpus, i);
        if (cpu->ocupada && cpu->pcb_actual != NULL){
            if (cpu->pcb_actual->prioridad > prioridad_mas_baja) {
                prioridad_mas_baja = cpu->pcb_actual->prioridad;
                cpu_a_desalojar    = cpu;
            }
        }
    }
 
    if (cpu_a_desalojar == NULL) return false;
 
    t_pcb* desalojado = cpu_a_desalojar->pcb_actual;
    log_info(logger, "## (%d) Prioridad: %d - Desalojado por cola más prioritaria por el proceso %d con prioridad %d", desalojado->PID, desalojado->prioridad, pcb_entrante->PID, pcb_entrante->prioridad);
    t_buffer* buf = crear_buffer(sizeof(uint32_t));
    agregar_a_buffer(buf, &(desalojado->PID), sizeof(uint32_t));

    if(cpu_a_desalojar->socket_interrupt > 0){
        empaquetar(buf, cpu_a_desalojar->socket_interrupt, OPCPU_INTERRUPT_PROC);
    }else{
        free(buf->stream);
        free(buf);
    }
 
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

void iniciar_desalojo_por_compactacion(t_cpu* cpu_solicitante){
    log_info(logger, "## Inicio de compactación");
    pthread_mutex_lock(&mutex_planificacion_frenada);

    pthread_mutex_lock(&mutex_lista_cpus);
    for (int i = 0; i < list_size(lista_cpus); i++){
        t_cpu* otra_cpu = list_get(lista_cpus, i);
        if (otra_cpu->ocupada && otra_cpu->pcb_actual != NULL && otra_cpu->socket != cpu_solicitante->socket) {
            t_buffer* buf = crear_buffer(sizeof(uint32_t));
            agregar_a_buffer(buf, &(otra_cpu->pcb_actual->PID), sizeof(uint32_t));
            empaquetar(buf, otra_cpu->socket_interrupt, OPCPU_INTERRUPT_PROC);
        }
    }
    pthread_mutex_unlock(&mutex_lista_cpus);
}

void finalizar_operacion_io_y_ready(uint32_t pid){
    t_pcb* pcb = buscar_pcb_global(pid);
    
    if(pcb != NULL) {
        if(pcb->estado == BLOCKED){
            pcb->estado = READY;
            log_info(logger, "## (%d) Pasa del estado BLOCKED al estado READY", pcb->PID);
            log_info(logger, "## (%d) finalizó IO y pasa a READY", pcb->PID);

            pthread_mutex_lock(&mutex_cola_ready);
            if(nivel_cmn > 0){
                queue_push(colas_multinivel[pcb->prioridad], pcb);
            }else{
                queue_push(cola_ready, pcb);
            }
            pthread_mutex_unlock(&mutex_cola_ready);
            sem_post(&sem_procesos_en_ready);
            
        }else if(pcb->estado == SUSP_BLOCKED){
            pcb->estado = SUSP_READY;
            log_info(logger, "## (%d) Pasa del estado SUSP_BLOCKED al estado SUSP_READY", pcb->PID);
            log_info(logger, "## (%d) finalizó IO y pasa a SUSP. READY", pcb->PID);

            pthread_mutex_lock(&mutex_lista_susp_ready);
            list_add(lista_susp_ready, pcb);
            pthread_mutex_unlock(&mutex_lista_susp_ready);
        }
    }
}