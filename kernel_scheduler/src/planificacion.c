#include "headers/planificacion.h"
extern pid_counter;


// empiezo con el tratamiento de la syscall de creacion de procesos

void gestionar_creacion_proceso(char* path_proceso, int prioridad){

    //mutex
    pid_counter++; // lo pongo asi por la concurrencia
    int pid_asign=pid_counter;
    //mutex

    /*
    t_buffer* buffer = malloc(sizeof(t_buffer));
    int length_path = strlen(path_proceso)+1;
    buffer->size = sizeof(uint32_t) + sizeof(int) + length_path;
    buffer->stream = malloc(buffer->size);

    int offset = 0;
    memcpy(buffer->stream+offset, &pid_asign,sizeof(uint32_t));
    offset+=sizeof(uint32_t);
    memcpy(buffer->stream + offset, &length_path, sizeof(int));
    offset+=sizeof(uint32_t);
    memcpy(buffer->stream + offset, path_proceso, length_path);

    empaquetar(buffer, socket_conexion, OP_INIT_PROC);

    int respuesta;
    int bytes = recv(buffer, &respuesta, sizeof(int),MSG_WAITALL); 

    if(bytes<0){
        // log error
        return;
    }

    if(respuesta!=ACEPTADO){
        //log error
        return;
    }
        SE USA PERO NO ACA. LO GUARDO
    */

    t_pcb* pcb = malloc(sizeof(t_pcb));
    pcb->estado=NEW;
    pcb->PID=pid_asign;
    pcb->path=string_duplicate(path_proceso); //rev
    pcb->prioridad = prioridad;
    //y resto de elementos (si hay)

    //log

    //mutex
    queue_push(cola_new,pcb);
    //mutex

    //sem de productor consumidor al plan.larg
}//listo

void* planificador_largo(){
    while(1){
        // aviso de creacion de nuevo proceso

    //mutex a cola new
    t_pcb* pcb = queue_pop(cola_new);
    //mutex

    pcb->estado = READY;

    //mutex
    queue_push(cola_ready,pcb);
    //mutex
    }

    return NULL;

} //listo

void* planificador_corto(){
    char* algoritmo = config_get_string_value(config, "PLANIFICATION_ALGORITHM");
    int quantum_rr = config_get_int_value(config, "RR_QUANTUM");

    if(strcmp(algoritmo,"FIFO")==0){
        fifo();
    }else if(strcmp(algoritmo,"RR")==0){
        rr();
    }else if(strcmp(algoritmo,"CMN")==0){
        //cmn();
    }else{
        //log error de alg desconocido
    }
    return NULL;
}

// plani corto_ algoritmos

void fifo(){
    while(1){
        // semaforo de procesos en ready
        // semaforo de cpus libres

        if(queue_is_empty(cola_ready)){
            // devolver semaforos
        }
        t_pcb* pcb = queue_peek(cola_ready);

        t_cpu* cpu = elegir_cpu_libre();
        if(!cpu){
            // devolver semaforos por desconexion o no libres
        }
        pcb = queue_pop(cola_ready);
        mandar_proc_a_cpu(pcb,cpu);
    }
}

void rr(){
    while(1){
        // semaforo de procesos en ready
        // semaforo de cpus libres

        if(queue_is_empty(cola_ready)){
            // devolver semaforos
        }
        t_pcb* pcb = queue_peek(cola_ready);
        //devolver mutex

        t_cpu* cpu = elegir_cpu_libre();
        if(!cpu){
            //devolver a la cola y devolver semaforos
        }
        pcb = queue_pop(cola_ready);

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




t_cpu* elegir_cpu_libre(){
    if(lista_cpus == NULL || list_is_empty(lista_cpus)){
        return NULL;
    }
    t_cpu* cpu_elegido = NULL;

    //mutex
    for(int i=0; i< list_size(lista_cpus); i++){
        t_cpu* cpu = list_get(lista_cpus,i);
        if(!cpu->ocupada){
            cpu_elegido = cpu;
            cpu->ocupada = true;
            break;
        }
    }
    return cpu_elegido;
}

void mandar_proc_a_cpu(t_pcb* pcb, t_cpu* cpu){
    cpu->pcb_actual=pcb;
    int estado_anterior = pcb->estado;
    pcb->estado = EXEC;
    //LOG OBL

    t_buffer* buffer = malloc(sizeof(t_buffer));
    buffer->size = sizeof(uint32_t);
    buffer->stream = malloc(buffer->size);
    memcpy(buffer->stream, &(pcb->PID),sizeof(uint32_t));
    empaquetar(buffer,cpu->socket,OPCPU_SEND_PROC);

    free(buffer);
}

void* correr_quantum(void* arg){
    t_args_timer* args = (t_args_timer*)arg;
    usleep(quantum_rr * 1000);
    if(args->cpu->pcb_actual !=NULL && args->cpu->pcb_actual->PID == args->pid){ //sigue el mismo proceso
        t_buffer* buffer = malloc(sizeof(t_buffer));
        buffer->size=sizeof(uint32_t);
        buffer->stream=malloc(buffer->size);
        memcpy(buffer->stream,&(args->pid),sizeof(uint32_t));
        empaquetar(buffer,args->cpu->socket,OPCPU_INTERRUPT_PROC);
    } 
    free(args);
    return NULL;
}