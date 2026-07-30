#include "headers/conexiones.h"
#include <utils/headers/cod_ops.h>
#include <utils/headers/serializacion.h>
#include <sys/socket.h>

/**
 * Envía el handshake que el Kernel Scheduler espera al conectar:
 *   1) int HSK_CPU  (identifica al cliente como CPU)
 *   2) int cpu_id   (ID numérico de esta instancia de CPU)s
 */
static int enviar_handshake_cpu(int fd, int cpu_id, int opcode, t_log* logger) {
    t_buffer* handshake = crear_buffer(sizeof(uint32_t));
    uint32_t id = (uint32_t)cpu_id;
    agregar_a_buffer(handshake, &id, sizeof(uint32_t));
    empaquetar(handshake, fd, opcode);
    return 0;
}

int conectar_dispatch(t_config* config, t_log* logger, int cpu_id) {
    char* ip = config_get_string_value(config, "IP_KERNEL_SCHEDULER");
    long puerto = config_get_long_value(config, "PUERTO_KERNEL_SCHEDULER");

    int fd = crear_conexion(ip, puerto);
    if (fd < 0) {
        log_error(logger, "No se pudo conectar al Kernel Scheduler (dispatch)...");
        return -1;
    }

    if (enviar_handshake_cpu(fd, cpu_id, HSK_CPU, logger) < 0) {
        close(fd);
        return -1;
    }

    log_info(logger, "Conexión dispatch al Kernel Scheduler... fd=%d", fd);
    return fd;
}

int conectar_interrupt(t_config* config, t_log* logger, int cpu_id) {
    char* ip = config_get_string_value(config, "IP_KERNEL_SCHEDULER");
    long puerto = config_get_long_value(config, "PUERTO_KERNEL_SCHEDULER");

    int fd = crear_conexion(ip, puerto);
    if (fd < 0) {
        log_error(logger, "No se pudo conectar al Kernel Scheduler (interrupt)...");
        return -1;
    }

    if (enviar_handshake_cpu(fd, cpu_id, HSK_CPU_INTERRUPT, logger) < 0) {
        close(fd);
        return -1;
    }

    log_info(logger, "Conexión interrupt al Kernel Scheduler... fd=%d", fd);
    return fd;
}

int conectar_kernel_memory(t_config* config, t_log* logger, int cpu_id) {
    char* ip = config_get_string_value(config, "IP_KERNEL_MEMORY");
    long puerto = config_get_long_value(config, "PUERTO_KERNEL_MEMORY");

    int fd = crear_conexion(ip, puerto);
    if (fd < 0) {
        log_error(logger, "No se pudo conectar al Kernel Memory en %s:%ld", ip, puerto);
        return -1;
    }

    /* Identifica esta conexión como CPU ante Kernel Memory (análogo al
     * handshake HSK_CPU que se hace con el Kernel Scheduler), para que
     * enrute la conexión hacia manejoCPU(). */
    t_buffer* handshake = crear_buffer_dinamico();
    buffer_agregar_uint32(handshake, cpu_id);
    empaquetar(handshake, fd, CPU);

    log_info(logger, "Conexión al Kernel Memory en %s:%ld (fd=%d)", ip, puerto, fd);
    return fd;
}