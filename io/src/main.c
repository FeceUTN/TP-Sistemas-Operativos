#include "headers/main.h"
#include "headers/conexiones.h"
#include "headers/handlers.h"
#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>
#include <signal.h>

void inicializarRecursosIO(char* ruta_config, char* tipo_str_io);

static int fd_scheduler_global = -1;

static void liberar_y_salir(void) {
    if (fd_scheduler_global > 0) close(fd_scheduler_global);
    if (logger) log_destroy(logger);
    if (config) config_destroy(config);

    exit(EXIT_SUCCESS);
}

static void manejar_cierre(int senial) {
    (void) senial;

    if (logger) log_info(logger, "Señal de interrupción recibida. Cerrando módulo IO de forma segura...");

    liberar_y_salir();
}

void finalizar_por_desconexion_scheduler(void) {
    if (logger) log_warning(logger,
        "Se perdio la conexion con Kernel Scheduler mientras se esperaba entrada por consola. Cerrando IO STDIN...");

    liberar_y_salir();
}

//Leer tipo de IO
static io_type_t leer_tipo(const char* tipo_str_io) {
    if (strcmp(tipo_str_io,"STDIN") == 0) return IO_STDIN;
    if (strcmp(tipo_str_io,"STDOUT") == 0) return IO_STDOUT;
    if (strcmp(tipo_str_io,"SLEEP") == 0) return IO_SLEEP;

    fprintf(stderr,"Tipo de IO inválido: '%s'. Use STDIN, STDOUT o SLEEP.\n",tipo_str_io);
    exit(EXIT_FAILURE);
}

/*El bucle atiende peticiones del Kernel Scheduler de forma secuencial
Cada instancia del proceso solo maneja un tipo de IO
Para tener los tres tipos simultáneos se lanzan tres procesos independientes:
./bin/io io.config STDIN
./bin/io io.config STDOUT
./bin/io io.config SLEEP*/
static void bucle_io(int fd_scheduler, io_type_t tipo) {
    while (1) {
        t_paquete* paquete = recibir_paquete(fd_scheduler);
        if (paquete == NULL) {
            log_error(logger, "Conexión con Kernel Scheduler cerrada. Terminando.");
            break;
        }

        uint8_t op = paquete->codigo_operacion;

        switch (op) {
            case OP_IO_SLEEP:
                if (tipo == IO_SLEEP) {
                    manejar_sleep(fd_scheduler,paquete);
                } else {
                    log_error(logger,"Recibí OP_IO_SLEEP pero soy tipo %d",tipo);
                    eliminar_paquete(paquete);
                }
                break;

            case OP_IO_STDIN:
                if (tipo == IO_STDIN) {
                    manejar_stdin(fd_scheduler,paquete);
                } else {
                    log_error(logger,"Recibí OP_IO_STDIN pero soy tipo %d",tipo);
                    eliminar_paquete(paquete);
                }
                break;

            case OP_IO_STDOUT:
                if (tipo == IO_STDOUT) {
                    manejar_stdout(fd_scheduler,paquete);
                } else {
                    log_error(logger,"Recibí OP_IO_STDOUT pero soy tipo %d",tipo);
                    eliminar_paquete(paquete);
                }
                break;

            default:
                log_error(logger,"Op code desconocido: %u",op);
                eliminar_paquete(paquete);
                break;
        }
    }
}

//Uso: ./bin/io [Archivo Config] [Tipo]
//Tipo: STDIN | STDOUT | SLEEP
int main(int argc, char* argv[]){
    signal(SIGINT, manejar_cierre);
    signal(SIGTERM, manejar_cierre);

    if(argc<3){
        printf("Error al iniciar IO: faltan argumentos.\n");
        printf("Uso: %s [Archivo Config] [Tipo]\n", argv[0]);
        printf("Tipo: STDIN | STDOUT | SLEEP\n");
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];
    char* tipo_str_io = argv[2];

    //Inicializar logger y config
    inicializarRecursosIO(ruta_config, tipo_str_io);

    //Validar que el tipo de IO sea correcto
    io_type_t tipo = leer_tipo(tipo_str_io);
    /*
    if (strcmp(tipo_io,"STDIN") != 0 && strcmp(tipo_io,"STDOUT") != 0 && strcmp(tipo_io,"SLEEP") != 0) {
        log_error(logger, "Tipo de IO inválido: '%s'. Use STDIN, STDOUT o SLEEP.", tipo_io);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }*/

    log_info(logger, "Módulo IO iniciado como tipo: %s", tipo_str_io);

    //Conectar al Kernel Scheduler y hacer handshake con el tipo
    int fd_scheduler = conectar_scheduler(tipo_str_io);
    if (fd_scheduler < 0) {
        log_error(logger, "No se pudo establecer conexión con el Kernel Scheduler.");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    fd_scheduler_global = fd_scheduler;

    /*log_info(logger, "Conexión establecida con Kernel Scheduler.");*/

    //Bucle: atender peticiones hasta que el Kernel cierre la conexión
    bucle_io(fd_scheduler, tipo);

    close(fd_scheduler);
    fd_scheduler_global = -1;
    config_destroy(config);
    log_destroy(logger);

    return 0;
}

void inicializarRecursosIO(char* ruta_config, char* tipo_str_io) {

    config = config_create(ruta_config);
    if (config == NULL) {
        fprintf(stderr, "No se pudo abrir el archivo de configuración: %s\n", ruta_config);
        exit(EXIT_FAILURE);
    }

    char* config_log_level_str = config_get_string_value(config,"LOG_LEVEL");
    t_log_level nivel = (config_log_level_str != NULL)
        ? log_level_from_string(config_log_level_str)
        : LOG_LEVEL_INFO;

    //Nombre de log por tipo -> IO_STDIN.log, IO_STDOUT.log, IO_SLEEP.log
    char log_filename[64];
    snprintf(log_filename, sizeof(log_filename), "IO_%s.log", tipo_str_io);
    logger = log_create(log_filename, "IO", true, nivel);
    if (logger == NULL) {
        fprintf(stderr, "No se pudo crear el logger.\n");
        config_destroy(config);
        exit(EXIT_FAILURE);
    }
    /*if(config_log_level_str != NULL){
        t_log_level nivel = log_level_from_string(config_log_level_str);
        logger = log_create("IO.log","IO", true, nivel);
    }else{
        logger = log_create("IO.log","IO", true, LOG_LEVEL_INFO);
    }*/

    puerto_scheduler = config_get_long_value(config,"PUERTO_KERNEL_SCHEDULER");
    log_info(logger,"Configuración cargada. Puerto Kernel Scheduler: %ld", puerto_scheduler);
}