#include "headers/main.h"
#include "headers/conexiones.h"

void inicializarRecursosKMemory(char* ruta_config);

t_log* logger = NULL;
t_config* config = NULL;
long puerto_escucha = 0;
t_dictionary* tabla_procesos = NULL;
t_list* lista_memory_sticks = NULL;
int fd_KScheduler = -1;
t_swap* swap_info = NULL;

pthread_mutex_t mutex_tabla_procesos;
pthread_mutex_t mutex_lista_sticks;
pthread_mutex_t mutex_swap_info;
pthread_mutex_t mutex_compactacion;

int main(int argc, char* argv[]) {

    if(argc<2){ 
        printf("Error al iniciar Kernel Memory, falta de argumentos\n");
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];
    inicializarRecursosKMemory(ruta_config);
    int server_fd = crearServer();
    manejoServer(server_fd);
    return 0;
}

void inicializarRecursosKMemory(char* ruta_config){
    config=config_create(ruta_config);

    char* config_log_level_str = config_get_string_value(config, "LOG_LEVEL");
    if(config_log_level_str != NULL){
        t_log_level nivel = log_level_from_string(config_log_level_str);
        logger = log_create("KMemory.log", "KMemory", true, nivel);
    }else{
        logger = log_create("KMemory.log", "KMemory", true, LOG_LEVEL_INFO);
    }
    puerto_escucha=config_get_long_value(config,"PUERTO_ESCUCHA");

    tabla_procesos = dictionary_create();
    lista_memory_sticks = list_create();
    swap_info = NULL;

    pthread_mutex_init(&mutex_tabla_procesos, NULL);
    pthread_mutex_init(&mutex_lista_sticks, NULL);
    pthread_mutex_init(&mutex_swap_info, NULL);
    pthread_mutex_init(&mutex_compactacion, NULL);
}