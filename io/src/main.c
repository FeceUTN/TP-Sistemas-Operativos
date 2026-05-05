#include "headers/main.h"
#include "headers/conexiones.h"

void inicializarRecursosIO(char* ruta_config);

//Uso: ./bin/io [Archivo Config] [Tipo]
//Tipo: STDIN | STDOUT | SLEEP
int main(int argc, char* argv[]){
    if(argc<3){
        printf("Error al iniciar IO: faltan argumentos.\n");
        printf("Uso: %s [Archivo Config] [Tipo]\n", argv[0]);
        printf("Tipo: STDIN | STDOUT | SLEEP\n");
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];
    char* tipo_io = argv[2];

    //Inicializar logger y config
    inicializarRecursosIO(ruta_config);

    //Validar que el tipo de IO sea correcto
    if (strcmp(tipo_io,"STDIN") != 0 && strcmp(tipo_io,"STDOUT") != 0 && strcmp(tipo_io,"SLEEP") != 0) {
        log_error(logger, "Tipo de IO inválido: '%s'. Use STDIN, STDOUT o SLEEP.", tipo_io);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    log_info(logger, "Módulo IO iniciado como tipo: %s", tipo_io);

    //Conectar al Kernel Scheduler
    int fd_scheduler = conectar_scheduler();
    if (fd_scheduler < 0) {
        log_error(logger, "No se pudo establecer conexión con el Kernel Scheduler.");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    /*log_info(logger, "Conexión establecida con Kernel Scheduler.");*/

    //Mantener el proceso para que el Kernel pueda verificar la conexión
    pause();

    close(fd_scheduler);
    config_destroy(config);
    log_destroy(logger);

    return 0;
}

void inicializarRecursosIO(char* ruta_config) {

    config=config_create(ruta_config);

    char* config_log_level_str = config_get_string_value(config,"LOG_LEVEL");
    if(config_log_level_str != NULL){
        t_log_level nivel = log_level_from_string(config_log_level_str);
        logger = log_create("IO.log","IO", true, nivel);
    }else{
        logger = log_create("IO.log","IO", true, LOG_LEVEL_INFO);
    }

    puerto_scheduler = config_get_long_value(config,"PUERTO_KERNEL_SCHEDULER");
    log_info(logger,"Configuración cargada. Puerto Kernel Scheduler: %ld", puerto_scheduler);
}