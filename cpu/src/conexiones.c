#include "headers/conexiones.h"
#include <utils/headers/cod_ops.h>
#include <utils/headers/serializacion.h>
#include <sys/socket.h>

/**
 * Envía el handshake que el Kernel Scheduler espera al conectar:
 *   1) int HSK_CPU  (identifica al cliente como CPU)
 *   2) int cpu_id   (ID numérico de esta instancia de CPU)
 */
static int enviar_handshake_cpu(int fd, int cpu_id, t_log* logger) {
    int hsk = HSK_CPU;
    if (send(fd, &hsk, sizeof(int), 0) < 0) {
        log_error(logger, "Error al enviar handshake HSK_CPU");
        return -1;
    }
    if (send(fd, &cpu_id, sizeof(int), 0) < 0) {
        log_error(logger, "Error al enviar cpu_id en handshake");
        return -1;
    }
    return 0;
}

int conectar_dispatch(t_config* config, t_log* logger, int cpu_id) {
    char* ip = config_get_string_value(config, "IP_KERNEL_SCHEDULER");
    long puerto = config_get_long_value(config, "PUERTO_KERNEL_SCHEDULER");

    int fd = crear_conexion(ip, puerto);
    if (fd < 0) {
        log_error(logger, "No se pudo conectar al Kernel Scheduler (dispatch) en %s:%ld", ip, puerto);
        return -1;
    }

    // Enviar handshake que espera el KS
    if (enviar_handshake_cpu(fd, cpu_id, logger) < 0) {
        close(fd);
        return -1;
    }

    log_info(logger, "Conexión dispatch al Kernel Scheduler en %s:%ld (fd=%d, cpu_id=%d)", ip, puerto, fd, cpu_id);
    return fd;
}

int conectar_interrupt(t_config* config, t_log* logger, int cpu_id) {
    char* ip = config_get_string_value(config, "IP_KERNEL_SCHEDULER");
    long puerto = config_get_long_value(config, "PUERTO_KERNEL_SCHEDULER");

    int fd = crear_conexion(ip, puerto);
    if (fd < 0) {
        log_error(logger, "No se pudo conectar al Kernel Scheduler (interrupt) en %s:%ld", ip, puerto);
        return -1;
    }

    // Enviar handshake que espera el KS
    if (enviar_handshake_cpu(fd, cpu_id, logger) < 0) {
        close(fd);
        return -1;
    }

    log_info(logger, "Conexión interrupt al Kernel Scheduler en %s:%ld (fd=%d, cpu_id=%d)", ip, puerto, fd, cpu_id);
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