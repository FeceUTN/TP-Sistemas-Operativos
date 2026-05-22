#include "headers/dispatch.h"
#include "headers/serializacion.h"
#include <stdlib.h>
#include <string.h>



int dispatch_recibir_pid(int fd_dispatch, t_log* logger) {
    t_paquete* paquete = recibir_paquete(fd_dispatch);
    if (!paquete) {
        log_error(logger, "Dispatch: error al recibir PID (conexión cerrada?)");
        return -1;
    }

    if (paquete->codigo_operacion != OP_DISPATCH_PROCESO) {
        log_error(logger, "Dispatch: opcode inesperado %d (esperaba DISPATCH_PROCESO)",
                  paquete->codigo_operacion);
        eliminar_paquete(paquete);
        return -1;
    }

    uint32_t pid = buffer_leer_uint32(paquete->buffer);
    eliminar_paquete(paquete);

    log_info(logger, "Dispatch: recibido PID %u para ejecutar", pid);
    return (int)pid;
}

void dispatch_enviar_syscall(int fd_dispatch, contexto_ejecucion_t* ctx,
                             info_syscall_t* syscall_info, t_log* logger) {
    t_buffer* buffer = serializar_contexto(ctx);

   
    buffer_agregar_uint8(buffer, (uint8_t)syscall_info->tipo);

   
    buffer_agregar_uint8(buffer, (uint8_t)syscall_info->argc);
    for (int i = 0; i < syscall_info->argc; i++) {
        buffer_agregar_string(buffer, syscall_info->args[i]);
    }

    empaquetar(buffer, fd_dispatch, OP_SYSCALL);
    log_info(logger, "Dispatch: enviada syscall tipo %d para PID %u", syscall_info->tipo, ctx->pid);
}

void dispatch_enviar_exit(int fd_dispatch, contexto_ejecucion_t* ctx, t_log* logger) {
    t_buffer* buffer = serializar_contexto(ctx);
    empaquetar(buffer, fd_dispatch, OP_EXIT_PROCESO);
    log_info(logger, "Dispatch: enviado EXIT para PID %u", ctx->pid);
}

void dispatch_enviar_desalojo(int fd_dispatch, contexto_ejecucion_t* ctx,
                              motivo_desalojo motivo, t_log* logger) {
    t_buffer* buffer = serializar_contexto(ctx);
    buffer_agregar_uint8(buffer, (uint8_t)motivo);
    empaquetar(buffer, fd_dispatch, OP_DESALOJO);
    log_info(logger, "Dispatch: enviado desalojo para PID %u (motivo: %d)", ctx->pid, motivo);
}
