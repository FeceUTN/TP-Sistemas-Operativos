#include <headers/conexiones.h>

int iniciar_conexion_kmem(char* ip, long puerto) {
    int fd = crear_conexion(ip, puerto);
    if (fd < 0) {
        log_error(logger, "Fallo en conexion con Kernel Memory");
        return -1;
    }

    uint32_t tam_bloque = block_size;
    uint32_t tam_total = (uint32_t)config_get_long_value(config, "SWAP_FILE_SIZE");

    t_buffer* buf = crear_buffer(sizeof(uint32_t) * 2);
    agregar_a_buffer(buf, &tam_bloque, sizeof(uint32_t));
    agregar_a_buffer(buf, &tam_total,  sizeof(uint32_t));
    empaquetar(buf, fd, SWAP);

    log_info(logger, "## Conectado a Kernel Memory");

    return fd;
}

void loop_swap(int fd_kmemory) {
    log_info(logger, "SWAP listo. Esperando peticiones del Kernel Memory...");
    while(1) {
        t_paquete* paquete = recibir_paquete(fd_kmemory);
        if (paquete == NULL) {
            log_error(logger, "Kernel Memory desconectado. Terminando.");
            break;
        }
        switch (paquete->codigo_operacion) {
            case OPSWAP_READ: {
                uint32_t num_bloque;
                leer_de_buffer(paquete->buffer, &num_bloque, sizeof(uint32_t));
                eliminar_paquete(paquete);

                log_info(logger, "## Lectura del bloque: %u", num_bloque);

                void* datos = malloc(block_size);
                long offset = (long)num_bloque * (long)block_size;

                if (fseek(swap_file, offset, SEEK_SET) != 0 || fread(datos, 1, block_size, swap_file) != block_size) {
                    log_error(logger, "Error al leer bloque %u del archivo SWAP", num_bloque);
                    memset(datos, 0, block_size);
                }
                t_buffer* resp = crear_buffer(block_size);
                agregar_a_buffer(resp, datos, block_size);
                empaquetar(resp, fd_kmemory, OPSWAP_READ);
                free(datos);
                break;
            }
            case OPSWAP_WRITE: {
                uint32_t num_bloque;
                leer_de_buffer(paquete->buffer, &num_bloque, sizeof(uint32_t));

                void* datos = malloc(block_size);
                leer_de_buffer(paquete->buffer, datos, block_size);
                eliminar_paquete(paquete);

                log_info(logger, "## Escritura del bloque: %u", num_bloque);

                long offset = (long)num_bloque * (long)block_size;
                int ok = ACEPTADO;

                if (fseek(swap_file, offset, SEEK_SET) != 0 || fwrite(datos, 1, block_size, swap_file) != block_size) {
                    log_error(logger, "Error al escribir bloque %u en el archivo SWAP", num_bloque);
                    ok = DENEGADO;
                } else {
                    fflush(swap_file);
                }

                free(datos);
                t_buffer* resp = crear_buffer(sizeof(uint32_t));
                uint32_t confirmacion = (uint32_t)ok;
                agregar_a_buffer(resp, &confirmacion, sizeof(uint32_t));
                empaquetar(resp, fd_kmemory, OPSWAP_WRITE);
                break;
            }
            default:
                log_error(logger, "Operación desconocida del KMemory: %d", paquete->codigo_operacion);
                eliminar_paquete(paquete);
                break;
        }
    }
}