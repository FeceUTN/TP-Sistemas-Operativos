#include "headers/cpu.h"
#include "headers/conexiones.h"
#include "headers/interrupciones.h"
#include "headers/ciclo_instruccion.h"
#include "headers/dispatch.h"
#include "headers/serializacion.h"
#include "headers/registros.h"
#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>


// Pide a Kernel Memory el SEGMENT_MAX_SIZE configurado. La CPU lo necesita
static int cpu_pedir_segment_max_size(cpu_state_t* cpu, t_log* logger) {
    t_buffer* buf = crear_buffer_dinamico();
    empaquetar(buf, cpu->fd_kernel_memory, OP_GET_SEGMENT_SIZE);

    t_paquete* resp = recibir_paquete(cpu->fd_kernel_memory);
    if (!resp) {
        log_error(logger, "No se pudo obtener SEGMENT_MAX_SIZE de Kernel Memory");
        return -1;
    }

    if (resp->codigo_operacion != OP_SEGMENT_SIZE_RESPONSE) {
        log_error(logger, "Opcode inesperado %d al pedir SEGMENT_MAX_SIZE",
                  resp->codigo_operacion);
        eliminar_paquete(resp);
        return -1;
    }

    cpu->segment_max_size = buffer_leer_uint32(resp->buffer);
    eliminar_paquete(resp);

    log_info(logger, "SEGMENT_MAX_SIZE recibido de Kernel Memory: %u", cpu->segment_max_size);
    return 0;
}

int cpu_inicializar(cpu_state_t* cpu, t_config* config, t_log* logger, const char* cpu_id) {
    memset(cpu, 0, sizeof(cpu_state_t));

    cpu->cpu_id = strdup(cpu_id);
    cpu->ejecutando = false;

    int id_numerico = atoi(cpu_id);

    // Conexiones al Kernel Scheduler (con handshake HSK_CPU + cpu_id)
    cpu->fd_dispatch = conectar_dispatch(config, logger, id_numerico);
    if (cpu->fd_dispatch < 0) return -1;

    cpu->fd_interrupt = conectar_interrupt(config, logger, id_numerico);
    if (cpu->fd_interrupt < 0) return -1;

    // Conexión al Kernel Memory (con handshake CPU)
    cpu->fd_kernel_memory = conectar_kernel_memory(config, logger, id_numerico);
    if (cpu->fd_kernel_memory < 0) return -1;

    if (cpu_pedir_segment_max_size(cpu, logger) < 0) return -1;

    // Inicializar interrupciones
    interrupts_inicializar(cpu);

    // Lanzar hilo de interrupciones
    interrupt_thread_args_t* args = malloc(sizeof(interrupt_thread_args_t));
    args->cpu = cpu;
    args->logger = logger;

    pthread_t hilo_int;
    pthread_create(&hilo_int, NULL, hilo_interrupciones, args);
    pthread_detach(hilo_int);

    log_info(logger, "CPU [%s] inicializada correctamente", cpu_id);
    return 0;
}


void cpu_loop_principal(cpu_state_t* cpu, t_log* logger) {
    while (1) {
        log_info(logger, "CPU [%s] esperando proceso del Kernel Scheduler...", cpu->cpu_id);

        // Esperar PID del Kernel Scheduler via dispatch
        int pid = dispatch_recibir_pid(cpu->fd_dispatch, logger);
        if (pid < 0) {
            log_error(logger, "Error al recibir PID - finalizando loop");
            break;
        }

        // Pedir contexto al Kernel Memory
        if (cpu_pedir_contexto(cpu, (uint32_t)pid, logger) < 0) {
            log_error(logger, "Error al obtener contexto para PID %d", pid);
            continue;
        }

        cpu->ejecutando = true;

        // Ejecutar ciclo de instrucciones
        ciclo_instruccion(cpu, logger);

        cpu->ejecutando = false;
    }
}


int cpu_pedir_contexto(cpu_state_t* cpu, uint32_t pid, t_log* logger) {
    t_buffer* buf = crear_buffer_dinamico();
    buffer_agregar_uint32(buf, pid);
    empaquetar(buf, cpu->fd_kernel_memory, OP_CONTEXT_REQUEST);

    t_paquete* resp = recibir_paquete(cpu->fd_kernel_memory);
    if (!resp) {
        log_error(logger, "Error al recibir contexto para PID %u", pid);
        return -1;
    }

    if (resp->codigo_operacion != OP_CONTEXT_RESPONSE) {
        log_error(logger, "Opcode inesperado %d al pedir contexto (esperaba CONTEXT_RESPONSE)",
                  resp->codigo_operacion);
        eliminar_paquete(resp);
        return -1;
    }

    deserializar_contexto(resp->buffer, &cpu->contexto);
    eliminar_paquete(resp);

    log_info(logger, "Contexto recibido para PID %u (PC=%u)", pid, cpu->contexto.registros.pc);
    return 0;
}


int cpu_guardar_contexto(cpu_state_t* cpu, t_log* logger) {
    t_buffer* buf = serializar_contexto(&cpu->contexto);
    empaquetar(buf, cpu->fd_kernel_memory, OP_CONTEXT_UPDATE);

    t_paquete* resp = recibir_paquete(cpu->fd_kernel_memory);
    if (!resp) {
        log_error(logger, "Error al guardar contexto para PID %u", cpu->contexto.pid);
        return -1;
    }
    eliminar_paquete(resp);
    return 0;
}


void cpu_destruir(cpu_state_t* cpu) {
    interrupts_destruir(cpu);

    if (cpu->fd_dispatch > 0) close(cpu->fd_dispatch);
    if (cpu->fd_interrupt > 0) close(cpu->fd_interrupt);
    if (cpu->fd_kernel_memory > 0) close(cpu->fd_kernel_memory);

    free(cpu->contexto.segmentos);
    free(cpu->cpu_id);
}
