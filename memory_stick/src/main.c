#include <headers/main.h>
#include <signal.h>

static int fd_kmemory_global = -1;
static int server_fd_global = -1;

static void manejar_cierre(int senial) {
    (void) senial;

    if (logger) log_info(logger, "Señal de interrupción recibida. Cerrando Memory Stick '%s' de forma segura...",
                          identificador_ms ? identificador_ms : "?");

    if (server_fd_global > 0) { close(server_fd_global); server_fd_global = -1; }
    if (fd_kmemory_global > 0) { close(fd_kmemory_global); fd_kmemory_global = -1; }
    if (memoria_principal) { free(memoria_principal); memoria_principal = NULL; }

    if (logger) log_destroy(logger);
    if (config) config_destroy(config);

    exit(EXIT_SUCCESS);
}

/*Extrae el número del final del identificador
"memStick1" -> 1
"memStick12" -> 12
sin número -> 0 */
static int extraer_numero(const char* identificador) {
    int len = strlen(identificador);
    int i = len - 1;
    while (i >= 0 && identificador[i] >= '0' && identificador[i] <= '9') i--;
    if (i == len - 1) return 0;
    return atoi(identificador + i + 1);
}

/*Genera el config propio de cada stick.
Lee IP, LOG_LEVEL y PUERTO_KERNEL_MEMORY del config base (memStick.config).
PUERTO_ESCUCHA= puerto_base + (numero_stick - 1)
MEMORY_DELAY= delay_ms pasado por parámetro
Escribe todo en "memStickN.config" y retorna su ruta.*/
char* generar_config(const char* ruta_config_base, const char* identificador, long delay_ms) {

    t_config* cfg_base = config_create((char*)ruta_config_base);
    if (cfg_base == NULL) {
        fprintf(stderr, "No se pudo abrir el config base: %s\n", ruta_config_base);
        exit(EXIT_FAILURE);
    }

    long puerto_base = config_get_long_value(cfg_base, "PUERTO_ESCUCHA");
    char* log_level = config_get_string_value(cfg_base, "LOG_LEVEL");
    char* ip_km = config_get_string_value(cfg_base, "IP_KERNEL_MEMORY");
    long puerto_km = config_get_long_value(cfg_base, "PUERTO_KERNEL_MEMORY");

    // Puerto único por instancia.
    int numero = extraer_numero(identificador);
    long puerto_propio = puerto_base + (numero > 0 ? numero - 1 : 0);

    // Nombre del config generado: "memStick1.config", "memStick2.config", etc.
    char* ruta_nuevo = malloc(strlen(identificador) + 8);
    sprintf(ruta_nuevo, "%s.config", identificador);

    FILE* f = fopen(ruta_nuevo, "w");
    if (f == NULL) {
        fprintf(stderr, "No se pudo crear el config: %s\n", ruta_nuevo);
        config_destroy(cfg_base);
        free(ruta_nuevo);
        exit(EXIT_FAILURE);
    }

    fprintf(f, "# Config generado automáticamente para %s\n", identificador);
    fprintf(f, "LOG_LEVEL=%s\n", log_level ? log_level : "INFO");
    fprintf(f, "MEMORY_DELAY=%ld\n", delay_ms);
    fprintf(f, "PUERTO_ESCUCHA=%ld\n", puerto_propio);
    fprintf(f, "IP_KERNEL_MEMORY=%s\n", ip_km ? ip_km  : "127.0.1.1");
    fprintf(f, "PUERTO_KERNEL_MEMORY=%ld\n", puerto_km);

    fclose(f);
    config_destroy(cfg_base);

    return ruta_nuevo;
}

// Uso: ./bin/memory_stick [Archivo Config] [Tamanio] [Delay ms] [Identificador]
int main(int argc, char* argv[]) {
    signal(SIGINT, manejar_cierre);
    signal(SIGTERM, manejar_cierre);

    if (argc < 5) {
        printf("Error al iniciar Memory Stick: faltan argumentos.\n");
        printf("Uso: %s [Archivo Config] [Tamanio] [Delay ms] [Identificador]\n", argv[0]);
        printf("  Ejemplo: %s memStick.config 512 1500 memStick1\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char* ruta_config_base = argv[1];
    tamanio_memoria = (uint32_t)atoi(argv[2]);
    long delay_arg = atol(argv[3]);
    const char* identificador = argv[4];

    // Genera un config propio con puerto y delay independientes.
    char* ruta_config_propio = generar_config(ruta_config_base, identificador, delay_arg);

    // Inicializa logger y config.
    inicializar_recursos_ms(ruta_config_propio, identificador);
    free(ruta_config_propio);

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

void inicializar_recursos_ms(const char* ruta_config_propio, const char* identificador) {
    identificador_ms = (char*)identificador;

    config = config_create((char*)ruta_config_propio);
    if (config == NULL) {
        fprintf(stderr, "No se pudo abrir el config generado: %s\n", ruta_config_propio);
        exit(EXIT_FAILURE);
    }

    char* log_level_str = config_get_string_value(config, "LOG_LEVEL");
    t_log_level nivel = (log_level_str != NULL)
                              ? log_level_from_string(log_level_str)
                              : LOG_LEVEL_INFO;

    // Log único por instancia.
    char log_filename[128];
    snprintf(log_filename, sizeof(log_filename), "%s.log", identificador);

    logger = log_create(log_filename, (char*)identificador, true, nivel);
    if (logger == NULL) {
        fprintf(stderr, "No se pudo crear el logger.\n");
        config_destroy(config);
        exit(EXIT_FAILURE);
    }

    // Leer delay del config generado (que ya tiene el valor del argumento).
    memory_delay_ms = config_get_long_value(config, "MEMORY_DELAY");
    long puerto = config_get_long_value(config, "PUERTO_ESCUCHA");

    log_info(logger, "Memory Stick '%s' iniciado. Puerto: %ld | MEMORY_DELAY: %ld ms | Tamanio: %u bytes", identificador, puerto, memory_delay_ms, tamanio_memoria);
}