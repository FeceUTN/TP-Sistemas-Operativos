#include <headers/main.h>
#include <signal.h>

static int fd_kmemory_global = -1;
static int server_fd_global = -1;

static void liberar_y_salir(void) {
    if (server_fd_global > 0) { close(server_fd_global); server_fd_global = -1; }
    if (fd_kmemory_global > 0) { close(fd_kmemory_global); fd_kmemory_global = -1; }
    if (memoria_principal) { free(memoria_principal); memoria_principal = NULL; }

    if (logger) log_destroy(logger);
    if (config) config_destroy(config);

    exit(EXIT_SUCCESS);
}

static void manejar_cierre(int senial) {
    (void) senial;

    if (logger) log_info(logger, "Señal de interrupción recibida. Cerrando Memory Stick '%s' de forma segura...",
                          identificador_ms ? identificador_ms : "?");

    liberar_y_salir();
}

void finalizar_por_desconexion_kmem(void) {
    if (logger) log_error(logger, "Se perdio la conexion con Kernel Memory. Cerrando Memory Stick '%s'...",
                           identificador_ms ? identificador_ms : "?");

    liberar_y_salir();
}

// Uso: ./bin/memory_stick [Archivo Config] [Tamanio]
int main(int argc, char* argv[]) {
    signal(SIGINT, manejar_cierre);
    signal(SIGTERM, manejar_cierre);

    if (argc < 3) {
        printf("Error al iniciar Memory Stick: faltan argumentos.\n");
        printf("Uso: %s [Archivo Config] [Tamanio]\n", argv[0]);
        printf("  Ejemplo: %s memStick.config 512\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char* ruta_config = argv[1];
    tamanio_memoria = (uint32_t)atoi(argv[2]);

    inicializar_recursos_ms(ruta_config);

    // Reserva memoria.
    memoria_principal = malloc(tamanio_memoria);
    if (memoria_principal == NULL) {
        log_error(logger, "Fallo al reservar %u bytes de memoria.", tamanio_memoria);
        return EXIT_FAILURE;
    }
    memset(memoria_principal, 0, tamanio_memoria);
    log_info(logger, "Memoria de %u bytes reservada correctamente.", tamanio_memoria);

    // Conecta al Kernel Memory.
    int fd_kmemory = conectar_kernel_memory(tamanio_memoria);
    if (fd_kmemory < 0) {
        log_error(logger, "No se pudo conectar al Kernel Memory.");
        free(memoria_principal);
        return EXIT_FAILURE;
    }
    fd_kmemory_global = fd_kmemory;

    // Hilo que atiende los pedidos de lectura/escritura que Kernel Memory
    // manda por esta misma conexión (en nombre de la CPU).
    int* fd_kmemory_arg = malloc(sizeof(int));
    *fd_kmemory_arg = fd_kmemory;
    pthread_t hilo_kmemory;
    pthread_create(&hilo_kmemory, NULL, atender_kernel_memory, fd_kmemory_arg);
    pthread_detach(hilo_kmemory);

    // Inicia servidor para CPUs.
    int server_fd = crear_server();
    if (server_fd < 0) {
        log_error(logger, "No se pudo crear el servidor.");
        free(memoria_principal);
        close(fd_kmemory);
        return EXIT_FAILURE;
    }
    server_fd_global = server_fd;

    // Loop: acepta CPUs en hilos separados (bloqueante).
    loop_servidor(server_fd);

    free(memoria_principal);
    memoria_principal = NULL;
    close(fd_kmemory);
    close(server_fd);
    fd_kmemory_global = -1;
    server_fd_global = -1;
    config_destroy(config);
    log_destroy(logger);
    return EXIT_SUCCESS;
}

void inicializar_recursos_ms(const char* ruta_config) {
    config = config_create((char*)ruta_config);
    if (config == NULL) {
        fprintf(stderr, "No se pudo abrir el config: %s\n", ruta_config);
        exit(EXIT_FAILURE);
    }

    // IDENTIFICADOR es un campo propio del grupo (no lo exige la consigna),
    // pensado para poder levantar varios Memory Stick con logs/puertos
    // distintos sin cambiar la firma documentada del binario (2 argumentos).
    char* identificador = config_get_string_value(config, "IDENTIFICADOR");
    identificador_ms = identificador ? identificador : "MemoryStick";

    char* log_level_str = config_get_string_value(config, "LOG_LEVEL");
    t_log_level nivel = (log_level_str != NULL)
                              ? log_level_from_string(log_level_str)
                              : LOG_LEVEL_INFO;

    // Log único por instancia.
    char log_filename[128];
    snprintf(log_filename, sizeof(log_filename), "%s.log", identificador_ms);

    logger = log_create(log_filename, identificador_ms, true, nivel);
    if (logger == NULL) {
        fprintf(stderr, "No se pudo crear el logger.\n");
        config_destroy(config);
        exit(EXIT_FAILURE);
    }

    memory_delay_ms = config_get_long_value(config, "MEMORY_DELAY");
    long puerto = config_get_long_value(config, "PUERTO_ESCUCHA");

    log_info(logger, "Memory Stick '%s' iniciado. Puerto: %ld | MEMORY_DELAY: %ld ms | Tamanio: %u bytes", identificador_ms, puerto, memory_delay_ms, tamanio_memoria);
}