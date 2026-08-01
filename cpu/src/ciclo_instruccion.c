#include "headers/ciclo_instruccion.h"
#include "headers/decode.h"
#include "headers/instrucciones.h"
#include "headers/interrupciones.h" 
#include "headers/dispatch.h"
#include "headers/logs.h"
#include "headers/serializacion.h"
#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>
#include <stdlib.h>
#include <string.h>


char* fetch(cpu_state_t* cpu, t_log* logger) {
    uint32_t pid = cpu->contexto.pid;
    uint32_t pc = cpu->contexto.registros.pc;

    
    log_fetch(logger, pid, pc);

    
    t_buffer* buf = crear_buffer_dinamico();
    buffer_agregar_uint32(buf, pid);
    buffer_agregar_uint32(buf, pc);
    empaquetar(buf, cpu->fd_kernel_memory, OP_FETCH_INSTRUCCION);

   
    t_paquete* resp = recibir_paquete(cpu->fd_kernel_memory);
    if (!resp) {
        log_error(logger, "Fetch: error al recibir instrucción del Kernel Memory");
        return NULL;
    }

    if (resp->codigo_operacion != OP_INSTRUCCION_OK) {
        log_error(logger, "Fetch: opcode inesperado %d", resp->codigo_operacion);
        eliminar_paquete(resp);
        return NULL;
    }

    char* instruccion = buffer_leer_string(resp->buffer);
    eliminar_paquete(resp);

    return instruccion;
}

void ciclo_instruccion(cpu_state_t* cpu, t_log* logger) {
    bool continuar = true;

    while (continuar) {
        //fetch
        char* linea = fetch(cpu, logger);
        if (!linea) {
            log_error(logger, "Ciclo: error en fetch, abortando ciclo para PID %u",
                      cpu->contexto.pid);
            hay_interrupcion_pendiente(cpu, cpu->contexto.pid);
            /* Error de comunicación: desalojar el proceso */
            dispatch_enviar_desalojo(cpu->fd_dispatch, &cpu->contexto,
                                    MOTIVO_FIN_QUANTUM, logger);
            break;
        }

        //decode
        instruccion_t inst = decode(linea);
        free(linea);

        
        log_instruccion_ejecutada(logger, cpu->contexto.pid, inst.instruccion_str);

        //execute
        resultado_ejecucion resultado = ejecutar_instruccion(cpu, &inst, logger);

        switch (resultado) {
            case RESULTADO_CONTINUAR:
                
                cpu->contexto.registros.pc++;
                break;

            case RESULTADO_PC_MODIFICADO:
                
                break;

            case RESULTADO_SYSCALL:

                cpu->contexto.registros.pc++;


                cpu_guardar_contexto_interno(cpu, logger);
                hay_interrupcion_pendiente(cpu, cpu->contexto.pid);

                dispatch_enviar_syscall(cpu->fd_dispatch, &cpu->contexto,
                                       &cpu->ultima_syscall, logger);
                continuar = false;
                break;

            case RESULTADO_EXIT:

                cpu_guardar_contexto_interno(cpu, logger);
                hay_interrupcion_pendiente(cpu, cpu->contexto.pid);

                dispatch_enviar_exit(cpu->fd_dispatch, &cpu->contexto, logger);
                continuar = false;
                break;

            case RESULTADO_SEG_FAULT:
                cpu_guardar_contexto_interno(cpu, logger);
                hay_interrupcion_pendiente(cpu, cpu->contexto.pid);

                dispatch_enviar_desalojo(cpu->fd_dispatch, &cpu->contexto,
                                        MOTIVO_SEG_FAULT, logger);
                continuar = false;
                break;
        }

        if (!continuar) break;

        // check interrupciones
        if (hay_interrupcion_pendiente(cpu, cpu->contexto.pid)) {
            log_info(logger, "Desalojando PID %u por FIN_QUANTUM", cpu->contexto.pid);

           
            cpu_guardar_contexto_interno(cpu, logger);

            dispatch_enviar_desalojo(cpu->fd_dispatch, &cpu->contexto,
                                    MOTIVO_FIN_QUANTUM, logger);
            continuar = false;
        }
    }
}


void cpu_guardar_contexto_interno(cpu_state_t* cpu, t_log* logger) {
    t_buffer* buf = serializar_contexto(&cpu->contexto);
    empaquetar(buf, cpu->fd_kernel_memory, OP_CONTEXT_UPDATE);

    t_paquete* resp = recibir_paquete(cpu->fd_kernel_memory);
    if (resp) {
        eliminar_paquete(resp);
    } else {
        log_error(logger, "Error al guardar contexto en Kernel Memory para PID %u",
                  cpu->contexto.pid);
    }
}
