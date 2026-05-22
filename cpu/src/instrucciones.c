#include "headers/instrucciones.h"
#include "headers/registros.h"
#include "headers/logs.h"
#include "headers/serializacion.h"
#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>
#include <stdlib.h>
#include <string.h>


static void preparar_syscall(cpu_state_t* cpu, int tipo, instruccion_t* inst) {
    cpu->ultima_syscall.tipo = tipo;
    cpu->ultima_syscall.argc = inst->argc;
    for (int i = 0; i < inst->argc; i++) {
        strncpy(cpu->ultima_syscall.args[i], inst->args[i], MAX_LARGO_ARGS - 1);
    }
}



static resultado_ejecucion exec_noop(void) {
    //consume un ciclo
    return RESULTADO_CONTINUAR;
}

static resultado_ejecucion exec_set(cpu_state_t* cpu, instruccion_t* inst, t_log* logger) {
    const char* reg = inst->args[0];
    uint32_t valor = (uint32_t)atoi(inst->args[1]);

   
    if (strcasecmp(reg, "PC") == 0) {
        registro_set_valor(&cpu->contexto.registros, reg, valor);
        return RESULTADO_PC_MODIFICADO;
    }

    registro_set_valor(&cpu->contexto.registros, reg, valor);
    return RESULTADO_CONTINUAR;
}

static resultado_ejecucion exec_sum(cpu_state_t* cpu, instruccion_t* inst) {
    bool ok1, ok2;
    uint32_t val_dest = registro_obtener_valor(&cpu->contexto.registros, inst->args[0], &ok1);
    uint32_t val_orig = registro_obtener_valor(&cpu->contexto.registros, inst->args[1], &ok2);
    registro_set_valor(&cpu->contexto.registros, inst->args[0], val_dest + val_orig);
    return RESULTADO_CONTINUAR;
}

static resultado_ejecucion exec_sub(cpu_state_t* cpu, instruccion_t* inst) {
    bool ok1, ok2;
    uint32_t val_dest = registro_obtener_valor(&cpu->contexto.registros, inst->args[0], &ok1);
    uint32_t val_orig = registro_obtener_valor(&cpu->contexto.registros, inst->args[1], &ok2);
    registro_set_valor(&cpu->contexto.registros, inst->args[0], val_dest - val_orig);
    return RESULTADO_CONTINUAR;
}

static resultado_ejecucion exec_jnz(cpu_state_t* cpu, instruccion_t* inst) {
  
    bool ok;
    uint32_t val = registro_obtener_valor(&cpu->contexto.registros, inst->args[0], &ok);
    if (val != 0) {
        uint32_t offset = (uint32_t)atoi(inst->args[1]);
        cpu->contexto.registros.pc = offset;
        return RESULTADO_PC_MODIFICADO;
    }
    return RESULTADO_CONTINUAR;
}


static resultado_ejecucion exec_mov_in(cpu_state_t* cpu, instruccion_t* inst, t_log* logger) {
    const char* reg = inst->args[0];
    uint32_t direccion = (uint32_t)atoi(inst->args[1]);

    t_buffer* buf = crear_buffer_dinamico();
    buffer_agregar_uint32(buf, cpu->contexto.pid);
    buffer_agregar_uint32(buf, direccion);
    buffer_agregar_uint32(buf, 4); /* tamaño: 4 bytes (32 bits) */
    empaquetar(buf, cpu->fd_kernel_memory, OP_MEMORY_READ);

    t_paquete* resp = recibir_paquete(cpu->fd_kernel_memory);
    uint32_t valor = 0;
    if (resp && resp->codigo_operacion == OP_MEMORY_READ_OK && resp->buffer->size > 0) {
        valor = buffer_leer_uint32(resp->buffer);
    }
    if (resp) eliminar_paquete(resp);

    registro_set_valor(&cpu->contexto.registros, reg, valor);
    log_lectura_memoria(logger, cpu->contexto.pid, direccion, valor);

    return RESULTADO_CONTINUAR;
}


static resultado_ejecucion exec_mov_out(cpu_state_t* cpu, instruccion_t* inst, t_log* logger) {
    uint32_t direccion = (uint32_t)atoi(inst->args[0]);
    const char* reg = inst->args[1];
    bool ok;
    uint32_t valor = registro_obtener_valor(&cpu->contexto.registros, reg, &ok);

    t_buffer* buf = crear_buffer_dinamico();
    buffer_agregar_uint32(buf, cpu->contexto.pid);
    buffer_agregar_uint32(buf, direccion);
    buffer_agregar_uint32(buf, valor);
    empaquetar(buf, cpu->fd_kernel_memory, OP_MEMORY_WRITE);

    t_paquete* resp = recibir_paquete(cpu->fd_kernel_memory);
    if (resp) eliminar_paquete(resp);

    log_escritura_memoria(logger, cpu->contexto.pid, direccion, valor);

    return RESULTADO_CONTINUAR;
}


static resultado_ejecucion exec_copy_mem(cpu_state_t* cpu, instruccion_t* inst, t_log* logger) {
    uint32_t dir_dest = (uint32_t)atoi(inst->args[0]);
    uint32_t dir_orig = (uint32_t)atoi(inst->args[1]);

    t_buffer* buf_read = crear_buffer_dinamico();
    buffer_agregar_uint32(buf_read, cpu->contexto.pid);
    buffer_agregar_uint32(buf_read, dir_orig);
    buffer_agregar_uint32(buf_read, 4);
    empaquetar(buf_read, cpu->fd_kernel_memory, OP_MEMORY_READ);

    t_paquete* resp_read = recibir_paquete(cpu->fd_kernel_memory);
    uint32_t valor = 0;
    if (resp_read && resp_read->codigo_operacion == OP_MEMORY_READ_OK && resp_read->buffer->size > 0) {
        valor = buffer_leer_uint32(resp_read->buffer);
    }
    if (resp_read) eliminar_paquete(resp_read);
    log_lectura_memoria(logger, cpu->contexto.pid, dir_orig, valor);

    t_buffer* buf_write = crear_buffer_dinamico();
    buffer_agregar_uint32(buf_write, cpu->contexto.pid);
    buffer_agregar_uint32(buf_write, dir_dest);
    buffer_agregar_uint32(buf_write, valor);
    empaquetar(buf_write, cpu->fd_kernel_memory, OP_MEMORY_WRITE);

    t_paquete* resp_write = recibir_paquete(cpu->fd_kernel_memory);
    if (resp_write) eliminar_paquete(resp_write);
    log_escritura_memoria(logger, cpu->contexto.pid, dir_dest, valor);

    return RESULTADO_CONTINUAR;
}


static resultado_ejecucion exec_mutex_create(cpu_state_t* cpu, instruccion_t* inst) {
    preparar_syscall(cpu, SYSCALL_MUTEX_CREATE, inst);
    return RESULTADO_SYSCALL;
}

static resultado_ejecucion exec_mutex_lock(cpu_state_t* cpu, instruccion_t* inst) {
    preparar_syscall(cpu, SYSCALL_MUTEX_LOCK, inst);
    return RESULTADO_SYSCALL;
}

static resultado_ejecucion exec_mutex_unlock(cpu_state_t* cpu, instruccion_t* inst) {
    preparar_syscall(cpu, SYSCALL_MUTEX_UNLOCK, inst);
    return RESULTADO_SYSCALL;
}

static resultado_ejecucion exec_mem_alloc(cpu_state_t* cpu, instruccion_t* inst) {
    preparar_syscall(cpu, SYSCALL_MEM_ALLOC, inst);
    return RESULTADO_SYSCALL;
}

static resultado_ejecucion exec_mem_free(cpu_state_t* cpu, instruccion_t* inst) {
    preparar_syscall(cpu, SYSCALL_MEM_FREE, inst);
    return RESULTADO_SYSCALL;
}

static resultado_ejecucion exec_sleep(cpu_state_t* cpu, instruccion_t* inst) {
    preparar_syscall(cpu, SYSCALL_SLEEP, inst);
    return RESULTADO_SYSCALL;
}

static resultado_ejecucion exec_stdout(cpu_state_t* cpu, instruccion_t* inst) {
    preparar_syscall(cpu, SYSCALL_STDOUT, inst);
    return RESULTADO_SYSCALL;
}

static resultado_ejecucion exec_stdin(cpu_state_t* cpu, instruccion_t* inst) {
    preparar_syscall(cpu, SYSCALL_STDIN, inst);
    return RESULTADO_SYSCALL;
}

static resultado_ejecucion exec_init_proc(cpu_state_t* cpu, instruccion_t* inst) {
    preparar_syscall(cpu, SYSCALL_INIT_PROC, inst);
    return RESULTADO_SYSCALL;
}



resultado_ejecucion ejecutar_instruccion(cpu_state_t* cpu, instruccion_t* inst, t_log* logger) {
    switch (inst->opcode) {
        case INST_NOOP:         return exec_noop();
        case INST_SET:          return exec_set(cpu, inst, logger);
        case INST_SUM:          return exec_sum(cpu, inst);
        case INST_SUB:          return exec_sub(cpu, inst);
        case INST_JNZ:          return exec_jnz(cpu, inst);
        case INST_MOV_IN:       return exec_mov_in(cpu, inst, logger);
        case INST_MOV_OUT:      return exec_mov_out(cpu, inst, logger);
        case INST_COPY_MEM:     return exec_copy_mem(cpu, inst, logger);
        case INST_MUTEX_CREATE: return exec_mutex_create(cpu, inst);
        case INST_MUTEX_LOCK:   return exec_mutex_lock(cpu, inst);
        case INST_MUTEX_UNLOCK: return exec_mutex_unlock(cpu, inst);
        case INST_MEM_ALLOC:    return exec_mem_alloc(cpu, inst);
        case INST_MEM_FREE:     return exec_mem_free(cpu, inst);
        case INST_SLEEP:        return exec_sleep(cpu, inst);
        case INST_STDOUT:       return exec_stdout(cpu, inst);
        case INST_STDIN:        return exec_stdin(cpu, inst);
        case INST_INIT_PROC:    return exec_init_proc(cpu, inst);
        case INST_EXIT:         return RESULTADO_EXIT;
        default:
            log_error(logger, "Instrucción desconocida: %s", inst->instruccion_str);
            return RESULTADO_CONTINUAR;
    }
}
