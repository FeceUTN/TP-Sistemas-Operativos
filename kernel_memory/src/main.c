#include "headers/main.h"
#include "headers/conexiones.h"
#include <signal.h>

void inicializarRecursosKMemory(char* ruta_config);
static void liberar_recursos_kmemory(void);

t_log* logger = NULL;
t_config* config = NULL;
long puerto_escucha = 0;
t_dictionary* tabla_procesos = NULL;
t_list* lista_memory_sticks = NULL;
int fd_KScheduler = -1;
t_swap* swap_info = NULL;
static int server_fd_global = -1;

pthread_mutex_t mutex_tabla_procesos;
pthread_mutex_t mutex_lista_sticks;
pthread_mutex_t mutex_swap_info;
pthread_mutex_t mutex_compactacion;

static void manejar_cierre(int senial) {
    (void) senial;

    if (logger) log_info(logger, "Señal de interrupción recibida. Cerrando Kernel Memory de forma segura...");

    liberar_recursos_kmemory();

    if (logger) log_destroy(logger);
    if (config) config_destroy(config);

    exit(EXIT_SUCCESS);
}

void finalizar_por_bsod(void) {
    if (logger) log_error(logger, "## Memoria corrupta: apagando Kernel Memory y arrastrando a SWAP y Memory Sticks");

    liberar_recursos_kmemory();

    if (logger) log_destroy(logger);
    if (config) config_destroy(config);

    exit(EXIT_FAILURE);
}

int main(int argc, char* argv[]) {
    signal(SIGINT, manejar_cierre);
    signal(SIGTERM, manejar_cierre);

    if(argc<2){
        printf("Error al iniciar Kernel Memory, falta de argumentos\n");
        return EXIT_FAILURE;
    }

    char* ruta_config = argv[1];
    inicializarRecursosKMemory(ruta_config);
    server_fd_global = crearServer();
    manejoServer(server_fd_global);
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

static void liberar_valor_tabla_procesos(char* key, void* value) {
    size_t len = strlen(key);
    if (len > 5 && strcmp(key + len - 5, "_swap") == 0) {
        void liberar_seg_swap_info(void* v) {
            t_seg_swap_info* info = (t_seg_swap_info*) v;
            if (info) {
                free(info->bloques);
                free(info);
            }
        }
        dictionary_destroy_and_destroy_elements((t_dictionary*) value, liberar_seg_swap_info);
    } else {
        liberar_proceso((t_proceso*) value);
    }
}

static void liberar_recursos_kmemory(void) {
    if (server_fd_global > 0) { close(server_fd_global); server_fd_global = -1; }
    if (fd_KScheduler > 0) { close(fd_KScheduler); fd_KScheduler = -1; }

    pthread_mutex_lock(&mutex_tabla_procesos);
    if (tabla_procesos) {
        dictionary_iterator(tabla_procesos, liberar_valor_tabla_procesos);
        dictionary_destroy(tabla_procesos);
        tabla_procesos = NULL;
    }
    pthread_mutex_unlock(&mutex_tabla_procesos);

    pthread_mutex_lock(&mutex_lista_sticks);
    if (lista_memory_sticks) {
        for (int i = 0; i < list_size(lista_memory_sticks); i++) {
            t_memory_stick* stick = list_get(lista_memory_sticks, i);
            if (stick->fd > 0) close(stick->fd);
        }
        list_destroy_and_destroy_elements(lista_memory_sticks, free);
        lista_memory_sticks = NULL;
    }
    pthread_mutex_unlock(&mutex_lista_sticks);

    pthread_mutex_lock(&mutex_swap_info);
    if (swap_info) {
        if (swap_info->fd > 0) close(swap_info->fd);
        free(swap_info->bitmap_bloques);
        free(swap_info);
        swap_info = NULL;
    }
    pthread_mutex_unlock(&mutex_swap_info);

    pthread_mutex_destroy(&mutex_tabla_procesos);
    pthread_mutex_destroy(&mutex_lista_sticks);
    pthread_mutex_destroy(&mutex_swap_info);
    pthread_mutex_destroy(&mutex_compactacion);
}