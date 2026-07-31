#include "headers/main.h"
#include "headers/cpu.h"
#include "headers/structs.h"
#include <signal.h>


static void inicializar_logger_y_config(const char* ruta_config, const char* cpu_id);

static cpu_state_t cpu;
static volatile sig_atomic_t cpu_inicializada = 0;

static void manejar_cierre(int senial) {
    (void) senial;

    if (logger) {
        log_info(logger, "Señal de interrupción recibida. Cerrando CPU [%s] de forma segura...",
                 cpu.cpu_id ? cpu.cpu_id : "?");
    }

    if (cpu_inicializada) {
        cpu_destruir(&cpu);
        cpu_inicializada = 0;
    }

    if (logger) log_destroy(logger);
    if (config) config_destroy(config);

    exit(EXIT_SUCCESS);
}

int main(int argc, char* argv[]) {
    signal(SIGINT, manejar_cierre);
    signal(SIGTERM, manejar_cierre);

    if (argc < 2) {
        fprintf(stderr, "Uso: %s <ruta_config> [cpu_id]\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char* ruta_config = argv[1];
    const char* cpu_id = (argc >= 3) ? argv[2] : "CPU0";

    inicializar_logger_y_config(ruta_config, cpu_id);


    if (cpu_inicializar(&cpu, config, logger, cpu_id) < 0) {
        log_error(logger, "Error fatal al inicializar CPU [%s]", cpu_id);
        log_destroy(logger);
        config_destroy(config);
        return EXIT_FAILURE;
    }
    cpu_inicializada = 1;

    cpu_loop_principal(&cpu, logger);


    cpu_destruir(&cpu);
    cpu_inicializada = 0;
    log_destroy(logger);
    config_destroy(config);

    return EXIT_SUCCESS;
}

static void inicializar_logger_y_config(const char* ruta_config, const char* cpu_id) {
    config = config_create((char*)ruta_config);
    if (!config) {
        fprintf(stderr, "Error: no se pudo abrir config '%s'\n", ruta_config);
        exit(EXIT_FAILURE);
    }

   
    char log_filename[128];
    snprintf(log_filename, sizeof(log_filename), "Cpu_%s.log", cpu_id);

    char* config_log_level_str = config_get_string_value(config, "LOG_LEVEL");
    t_log_level nivel = LOG_LEVEL_INFO;
    if (config_log_level_str != NULL) {
        nivel = log_level_from_string(config_log_level_str);
    }

    logger = log_create(log_filename, (char*)cpu_id, true, nivel);
    if (!logger) {
        fprintf(stderr, "Error: no se pudo crear logger '%s'\n", log_filename);
        exit(EXIT_FAILURE);
    }

    log_info(logger, "============================================");
    log_info(logger, "CPU [%s] iniciando", cpu_id);
    log_info(logger, "Config: %s", ruta_config);
    log_info(logger, "============================================");
}