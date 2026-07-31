#include <headers/main.h>
#include <signal.h>

static int fd_kmemory_global = -1;

static void manejar_cierre(int senial) {
    (void) senial;

    if (logger) log_info(logger, "Señal de interrupción recibida. Cerrando SWAP de forma segura...");

    if (fd_kmemory_global > 0) { close(fd_kmemory_global); fd_kmemory_global = -1; }
    if (swap_file) { fclose(swap_file); swap_file = NULL; }

    if (logger) log_destroy(logger);
    if (config) config_destroy(config);

    exit(EXIT_SUCCESS);
}

int main(int argc, char* argv[]) {
    signal(SIGINT, manejar_cierre);
    signal(SIGTERM, manejar_cierre);

    if (argc < 2) {
        printf("Error al iniciar SWAP: faltan argumentos.\n");
        printf("Uso: %s [Archivo Config]\n", argv[0]);
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];

    inicializarRecursosSwap(ruta_config);

    //Asume que inicia siempre libre.
    swap_file = fopen(swap_file_path, "r+b");
    if (swap_file == NULL) {
        swap_file = fopen(swap_file_path, "w+b");
        if (swap_file == NULL) {
            log_error(logger, "No se pudo crear el archivo de SWAP: %s", swap_file_path);
            return EXIT_FAILURE;
        }
        //Se extiende al tamaño configurado escribiendo un byte al final.
        if (fseek(swap_file, (long)swap_file_size - 1, SEEK_SET) != 0 || fputc(0, swap_file) == EOF) {
            log_error(logger, "No se pudo inicializar el archivo de SWAP");
            fclose(swap_file);
            return EXIT_FAILURE;
        }
        fflush(swap_file);
        rewind(swap_file);
    }

    log_info(logger, "Archivo SWAP '%s' abierto (%u bytes, bloques de %u bytes)", swap_file_path, swap_file_size, block_size);

    int fd_kmemory = iniciar_conexion_kmem(ip_kmemory, puerto_kmemory);
    if (fd_kmemory < 0) {
        log_error(logger, "No se pudo conectar al Kernel Memory. Abortando.");
        fclose(swap_file);
        swap_file = NULL;
        return EXIT_FAILURE;
    }
    fd_kmemory_global = fd_kmemory;

    loop_swap(fd_kmemory);

    fclose(swap_file);
    swap_file = NULL;
    close(fd_kmemory);
    fd_kmemory_global = -1;
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}

void inicializarRecursosSwap(char* ruta_config) {
    config = config_create(ruta_config);
    if (config == NULL) {
        fprintf(stderr, "No se pudo abrir el archivo de configuracion: %s\n", ruta_config);
        exit(EXIT_FAILURE);
    }

    char* log_level_str = config_get_string_value(config, "LOG_LEVEL");
    t_log_level nivel   = (log_level_str != NULL) ? log_level_from_string(log_level_str) : LOG_LEVEL_INFO;
 
    logger = log_create("Swap.log", "Swap", true, nivel);
    if (logger == NULL) {
        fprintf(stderr, "No se pudo crear el logger.\n");
        config_destroy(config);
        exit(EXIT_FAILURE);
    }
 
    ip_kmemory = config_get_string_value(config, "IP_KMEMORY");
    puerto_kmemory = config_get_long_value(config,   "PUERTO_KMEMORY");
    swap_file_path = config_get_string_value(config, "SWAP_FILE_PATH");
    swap_file_size = (uint32_t)config_get_long_value(config, "SWAP_FILE_SIZE");
    block_size = (uint32_t)config_get_long_value(config, "BLOCK_SIZE");
 
    log_info(logger, "SWAP configurado: path=%s | size=%u | block=%u", swap_file_path, swap_file_size, block_size);
}