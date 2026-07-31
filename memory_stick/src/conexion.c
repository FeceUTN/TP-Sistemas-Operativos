#include "headers/conexion.h"

int conectar_kernel_memory(uint32_t tamanio) {
    char* ip = config_get_string_value(config, "IP_KERNEL_MEMORY");
    long  puerto = config_get_long_value(config, "PUERTO_KERNEL_MEMORY");

    if (ip == NULL) {
        log_error(logger, "No se encontro IP_KERNEL_MEMORY en el config de %s", identificador_ms);
        return -1;
    }

    int fd = crear_conexion(ip, puerto);
    if (fd < 0) {
        log_error(logger, "No se pudo conectar con Kernel Memory en %s:%ld", ip, puerto);
        return -1;
    }

    // Handshake: identificarse como MSTICK y enviar tamanio.
    t_buffer* buf = crear_buffer(sizeof(uint32_t));
    agregar_a_buffer(buf, &tamanio, sizeof(uint32_t));
    empaquetar(buf, fd, MSTICK);

    log_info(logger, "## Conectado a Kernel Memory");
    return fd;
}

// Servidor para CPUs.
int crear_server() {
    long puerto = config_get_long_value(config, "PUERTO_ESCUCHA");
    int server_fd = iniciar_servidor(puerto);
    if (server_fd < 0) {
        log_error(logger, "No se pudo iniciar el servidor en puerto %ld", puerto);
        return -1;
    }
    log_info(logger, "Servidor de '%s' iniciado en puerto: %ld", identificador_ms, puerto);
    return server_fd;
}

// Hilo por CPU.
typedef struct {
    int fd;
} t_cpu_arg;

// Loop de lectura/escritura sobre memoria_principal, compartido por las
// conexiones directas de CPU (atender_cpu) y por la conexión que este mismo
// Memory Stick abrió hacia Kernel Memory (atender_kernel_memory), ya que
// Kernel Memory reutiliza esa misma conexión para pedir lecturas/escrituras
// en nombre de la CPU (ver kernel_memory/src/operaciones.c).
static void manejar_pedidos_memoria(int fd, const char* origen) {
    while (1) {
        t_paquete* paquete = recibir_paquete(fd);
        if (paquete == NULL) {
            log_warning(logger, "%s desconectado", origen);
            break;
        }

        usleep((useconds_t)memory_delay_ms * 1000);

        switch (paquete->codigo_operacion) {

            // LECTURA.
            case OPCPU_READ: {
                uint32_t dir_fisica, size;
                leer_de_buffer(paquete->buffer, &dir_fisica, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &size, sizeof(uint32_t));
                eliminar_paquete(paquete);

                log_info(logger, "## Lectura de %u bytes", size);

                t_buffer* resp = crear_buffer(size);
                if (dir_fisica + size <= tamanio_memoria) {
                    memcpy(resp->stream, (char*)memoria_principal + dir_fisica, size);
                }
                else {
                    memset(resp->stream, 0, size);
                    log_error(logger, "Lectura fuera de rango: dir=%u size=%u total=%u", dir_fisica, size, tamanio_memoria);
                }
                empaquetar(resp, fd, OPCPU_READ);
                break;
            }

            // ESCRITURA.
            case OPCPU_WRITE: {
                uint32_t dir_fisica, size;
                leer_de_buffer(paquete->buffer, &dir_fisica, sizeof(uint32_t));
                leer_de_buffer(paquete->buffer, &size, sizeof(uint32_t));

                log_info(logger, "## Escritura de %u bytes", size);

                if (dir_fisica + size <= tamanio_memoria) {
                    memcpy((char*)memoria_principal + dir_fisica, (char*)paquete->buffer->stream + paquete->buffer->offset, size);
                }
                else {
                    log_error(logger, "Escritura fuera de rango: dir=%u size=%u total=%u", dir_fisica, size, tamanio_memoria);
                }
                eliminar_paquete(paquete);

                uint32_t confirmacion = ACEPTADO;
                t_buffer* resp = crear_buffer(sizeof(uint32_t));
                agregar_a_buffer(resp, &confirmacion, sizeof(uint32_t));
                empaquetar(resp, fd, OPCPU_WRITE);
                break;
            }

            default:
                log_error(logger, "Operacion desconocida: %d", paquete->codigo_operacion);
                eliminar_paquete(paquete);
                break;
        }
    }

    close(fd);
}

void* atender_cpu(void* arg) {
    t_cpu_arg* ctx = (t_cpu_arg*)arg;
    int fd = ctx->fd;
    free(ctx);

    uint32_t cpu_id = 0;
    recv(fd, &cpu_id, sizeof(uint32_t), MSG_WAITALL);
    log_info(logger, "## CPU %u Conectada", cpu_id);

    char origen[32];
    snprintf(origen, sizeof(origen), "CPU %u", cpu_id);
    manejar_pedidos_memoria(fd, origen);
    return NULL;
}

// Atiende, en un hilo aparte, los pedidos de lectura/escritura que llegan por
// la conexión que este Memory Stick abrió hacia Kernel Memory al arrancar
// (conectar_kernel_memory). Sin este hilo, Kernel Memory manda OPCPU_READ/
// OPCPU_WRITE por esa conexión y nadie los responde: la CPU queda esperando
// una respuesta que nunca llega.
void* atender_kernel_memory(void* arg) {
    int fd = *(int*)arg;
    free(arg);
    manejar_pedidos_memoria(fd, "Kernel Memory");
    finalizar_por_desconexion_kmem();
    return NULL;
}

void loop_servidor(int server_fd) {
    log_info(logger, "'%s' esperando conexiones de CPUs...", identificador_ms);
    while (1) {
        int cliente_fd = esperar_cliente(server_fd);
        if (cliente_fd < 0) continue;

        t_cpu_arg* ctx = malloc(sizeof(t_cpu_arg));
        ctx->fd = cliente_fd;

        pthread_t hilo;
        pthread_create(&hilo, NULL, atender_cpu, ctx);
        pthread_detach(hilo);
    }
}