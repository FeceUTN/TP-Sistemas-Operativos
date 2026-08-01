#include "headers/instrucciones.h"
#include "headers/registros.h"
#include "headers/logs.h"
#include "headers/serializacion.h"
#include "headers/mmu.h"
#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static uint32_t valor_para_log(const void* datos, uint32_t tamanio) {
    uint32_t valor = 0;
    uint32_t n = tamanio < sizeof(valor) ? tamanio : sizeof(valor);
    memcpy(&valor, datos, n);
    return valor;
}

/* Agrega bytes al final del buffer usando buffer->size como cursor, igual que
 * buffer_agregar_uint32/uint8. A diferencia de agregar_a_buffer() (que escribe
 * en buffer->offset), esto permite seguir appendeando sobre un buffer armado
 * con buffer_agregar_uint32 sin pisar los bytes ya cargados. */
static void buffer_agregar_bytes(t_buffer* buffer, const void* datos, uint32_t tamanio) {
    buffer->stream = realloc(buffer->stream, buffer->size + tamanio);
    memcpy((char*)buffer->stream + buffer->size, datos, tamanio);
    buffer->size += tamanio;
}


static void preparar_syscall(cpu_state_t* cpu, int tipo, instruccion_t* inst) {
    cpu->ultima_syscall.tipo = tipo;
    cpu->ultima_syscall.argc = inst->argc;
    for (int i = 0; i < inst->argc; i++) {
        strncpy(cpu->ultima_syscall.args[i], inst->args[i], MAX_LARGO_ARGS - 1);
        cpu->ultima_syscall.args[i][MAX_LARGO_ARGS - 1] = '\0';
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


/* MOV_IN (Registro Datos): lee de la dirección lógica en SI y guarda en "reg". */
static resultado_ejecucion exec_mov_in(cpu_state_t* cpu, instruccion_t* inst, t_log* logger) {
    const char* reg = inst->args[0];
    uint32_t dir_logica = cpu->contexto.registros.si;
    uint32_t tamanio = registro_es_8bits(reg) ? 1 : 4;

    uint32_t dir_fisica;
    if (!mmu_traducir_direccion(cpu, dir_logica, tamanio, &dir_fisica, logger)) {
        return RESULTADO_SEG_FAULT;
    }

    t_buffer* buf = crear_buffer_dinamico();
    buffer_agregar_uint32(buf, cpu->contexto.pid);
    buffer_agregar_uint32(buf, dir_fisica);
    buffer_agregar_uint32(buf, tamanio);
    empaquetar(buf, cpu->fd_kernel_memory, OP_MEMORY_READ);

    t_paquete* resp = recibir_paquete(cpu->fd_kernel_memory);
    uint32_t valor = 0;
    if (resp && resp->codigo_operacion == OP_MEMORY_READ_OK) {
        int resultado_km;
        leer_de_buffer(resp->buffer, &resultado_km, sizeof(int));
        if (resultado_km == 0) {
            uint8_t bytes[4] = {0};
            leer_de_buffer(resp->buffer, bytes, tamanio);
            memcpy(&valor, bytes, tamanio);
        } else {
            log_error(logger, "PID: %u - Error al leer dirección física %u en Kernel Memory",
                      cpu->contexto.pid, dir_fisica);
        }
    }
    if (resp) eliminar_paquete(resp);

    registro_set_valor(&cpu->contexto.registros, reg, valor);
    log_lectura_memoria(logger, cpu->contexto.pid, dir_fisica, valor);

    return RESULTADO_CONTINUAR;
}


/* MOV_OUT (Registro Datos): lee "reg" y lo escribe en la dirección lógica en DI. */
static resultado_ejecucion exec_mov_out(cpu_state_t* cpu, instruccion_t* inst, t_log* logger) {
    const char* reg = inst->args[0];
    bool ok;
    uint32_t valor = registro_obtener_valor(&cpu->contexto.registros, reg, &ok);

    uint32_t dir_logica = cpu->contexto.registros.di;
    uint32_t tamanio = registro_es_8bits(reg) ? 1 : 4;

    uint32_t dir_fisica;
    if (!mmu_traducir_direccion(cpu, dir_logica, tamanio, &dir_fisica, logger)) {
        return RESULTADO_SEG_FAULT;
    }

    t_buffer* buf = crear_buffer_dinamico();
    buffer_agregar_uint32(buf, cpu->contexto.pid);
    buffer_agregar_uint32(buf, dir_fisica);
    buffer_agregar_uint32(buf, tamanio);
    buffer_agregar_bytes(buf, &valor, tamanio);
    empaquetar(buf, cpu->fd_kernel_memory, OP_MEMORY_WRITE);

    t_paquete* resp = recibir_paquete(cpu->fd_kernel_memory);
    if (resp && resp->codigo_operacion == OP_MEMORY_WRITE_OK) {
        int resultado_km;
        leer_de_buffer(resp->buffer, &resultado_km, sizeof(int));
        if (resultado_km != 0) {
            log_error(logger, "PID: %u - Error al escribir dirección física %u en Kernel Memory",
                      cpu->contexto.pid, dir_fisica);
        }
    }
    if (resp) eliminar_paquete(resp);

    log_escritura_memoria(logger, cpu->contexto.pid, dir_fisica, valor);

    return RESULTADO_CONTINUAR;
}


/* COPY_MEM (Registro Tamaño): copia "tamanio" bytes desde la dirección lógica
 * en SI hacia la dirección lógica en DI. Si cualquiera de las dos direcciones
 * no traduce (o el rango no entra en su segmento), es Segmentation Fault y no
 * se llega a pedir nada a Kernel Memory. */
static resultado_ejecucion exec_copy_mem(cpu_state_t* cpu, instruccion_t* inst, t_log* logger) {
    bool ok;
    uint32_t tamanio = registro_obtener_valor(&cpu->contexto.registros, inst->args[0], &ok);

    uint32_t dir_logica_origen = cpu->contexto.registros.si;
    uint32_t dir_logica_destino = cpu->contexto.registros.di;

    uint32_t dir_fisica_origen, dir_fisica_destino;
    if (!mmu_traducir_direccion(cpu, dir_logica_origen, tamanio, &dir_fisica_origen, logger)) {
        return RESULTADO_SEG_FAULT;
    }
    if (!mmu_traducir_direccion(cpu, dir_logica_destino, tamanio, &dir_fisica_destino, logger)) {
        return RESULTADO_SEG_FAULT;
    }

    void* datos = calloc(1, tamanio);

    t_buffer* buf_read = crear_buffer_dinamico();
    buffer_agregar_uint32(buf_read, cpu->contexto.pid);
    buffer_agregar_uint32(buf_read, dir_fisica_origen);
    buffer_agregar_uint32(buf_read, tamanio);
    empaquetar(buf_read, cpu->fd_kernel_memory, OP_MEMORY_READ);

    t_paquete* resp_read = recibir_paquete(cpu->fd_kernel_memory);
    if (resp_read && resp_read->codigo_operacion == OP_MEMORY_READ_OK) {
        int resultado_km;
        leer_de_buffer(resp_read->buffer, &resultado_km, sizeof(int));
        if (resultado_km == 0) {
            leer_de_buffer(resp_read->buffer, datos, tamanio);
        } else {
            log_error(logger, "PID: %u - Error al leer dirección física %u en Kernel Memory",
                      cpu->contexto.pid, dir_fisica_origen);
        }
    }
    if (resp_read) eliminar_paquete(resp_read);
    log_lectura_memoria(logger, cpu->contexto.pid, dir_fisica_origen, valor_para_log(datos, tamanio));

    t_buffer* buf_write = crear_buffer_dinamico();
    buffer_agregar_uint32(buf_write, cpu->contexto.pid);
    buffer_agregar_uint32(buf_write, dir_fisica_destino);
    buffer_agregar_uint32(buf_write, tamanio);
    buffer_agregar_bytes(buf_write, datos, tamanio);
    empaquetar(buf_write, cpu->fd_kernel_memory, OP_MEMORY_WRITE);

    t_paquete* resp_write = recibir_paquete(cpu->fd_kernel_memory);
    if (resp_write) eliminar_paquete(resp_write);
    log_escritura_memoria(logger, cpu->contexto.pid, dir_fisica_destino, valor_para_log(datos, tamanio));

    free(datos);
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

static bool resolver_dir_y_tamanio(cpu_state_t* cpu, instruccion_t* inst, t_log* logger, uint32_t* dir_logica_out, uint32_t* tamanio_out) {
    if (inst->argc < 2) {
        log_error(logger, "PID: %u - Instrucción con argumentos insuficientes: %s",
                  cpu->contexto.pid, inst->instruccion_str);
        return false;
    }

    bool ok_dir, ok_tam;
    uint32_t dir_logica = registro_obtener_valor(&cpu->contexto.registros, inst->args[0], &ok_dir);
    uint32_t tamanio = registro_obtener_valor(&cpu->contexto.registros, inst->args[1], &ok_tam);
    if (!ok_dir || !ok_tam) {
        log_error(logger, "PID: %u - Registro inválido en '%s' ('%s','%s')",
                  cpu->contexto.pid, inst->instruccion_str, inst->args[0], inst->args[1]);
        return false;
    }

    uint32_t dir_fisica_descartada;   // solo para validar limites del segmento
    if (!mmu_traducir_direccion(cpu, dir_logica, tamanio, &dir_fisica_descartada, logger)) {
        return false;
    }

    *dir_logica_out = dir_logica;
    *tamanio_out = tamanio;
    return true;
}

static resultado_ejecucion exec_stdout(cpu_state_t* cpu, instruccion_t* inst, t_log* logger) {
    uint32_t dir_logica, tamanio;
    if (!resolver_dir_y_tamanio(cpu, inst, logger, &dir_logica, &tamanio)) {
        return RESULTADO_SEG_FAULT;
    }

    cpu->ultima_syscall.tipo = SYSCALL_STDOUT;
    cpu->ultima_syscall.argc = 2;
    snprintf(cpu->ultima_syscall.args[0], MAX_LARGO_ARGS, "%u", dir_logica);
    snprintf(cpu->ultima_syscall.args[1], MAX_LARGO_ARGS, "%u", tamanio);
    return RESULTADO_SYSCALL;
}

static resultado_ejecucion exec_stdin(cpu_state_t* cpu, instruccion_t* inst, t_log* logger) {
    uint32_t dir_logica, tamanio;
    if (!resolver_dir_y_tamanio(cpu, inst, logger, &dir_logica, &tamanio)) {
        return RESULTADO_SEG_FAULT;
    }

    cpu->ultima_syscall.tipo = SYSCALL_STDIN;
    cpu->ultima_syscall.argc = 2;
    snprintf(cpu->ultima_syscall.args[0], MAX_LARGO_ARGS, "%u", dir_logica);
    snprintf(cpu->ultima_syscall.args[1], MAX_LARGO_ARGS, "%u", tamanio);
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
        case INST_STDOUT:       return exec_stdout(cpu, inst, logger);
        case INST_STDIN:        return exec_stdin(cpu, inst, logger);
        case INST_INIT_PROC:    return exec_init_proc(cpu, inst);
        case INST_EXIT:         return RESULTADO_EXIT;
        default:
            log_error(logger, "Instrucción desconocida: %s", inst->instruccion_str);
            return RESULTADO_CONTINUAR;
    }
}
