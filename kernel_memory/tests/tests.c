#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "headers/memoria.h"
#include "headers/operaciones.h"
#include "headers/coordinacion.h"
#include <commons/log.h>
#include <commons/config.h>

t_log* logger;
t_config* config;
long puerto_escucha = 0;
t_dictionary* tabla_procesos;
t_list* lista_memory_sticks;
int fd_KScheduler = -1;
t_swap* swap_info = NULL;

pthread_mutex_t mutex_tabla_procesos;
pthread_mutex_t mutex_lista_sticks;
pthread_mutex_t mutex_swap_info;
pthread_mutex_t mutex_compactacion;

void inicializar_entorno() {
    FILE* f = fopen("test.cfg", "w");
    fputs("SEGMENT_MAX_SIZE=256\nALLOCATION_STRATEGY=BEST\nPATH_SCRIPTS=./\n", f);
    fclose(f);

    config = config_create("test.cfg");
    logger = log_create("test.log", "TEST", 0, LOG_LEVEL_DEBUG);
    
    tabla_procesos = dictionary_create();
    lista_memory_sticks = list_create();
    
    pthread_mutex_init(&mutex_tabla_procesos, NULL);
    pthread_mutex_init(&mutex_lista_sticks, NULL);
    pthread_mutex_init(&mutex_swap_info, NULL);
    pthread_mutex_init(&mutex_compactacion, NULL);
}

void limpiar_entorno() {
    log_destroy(logger);
    config_destroy(config);
    dictionary_destroy(tabla_procesos);
    list_destroy_and_destroy_elements(lista_memory_sticks, free);
    remove("test.cfg");
    remove("test.log");
}

void test_creacion_y_finalizacion_proceso() {
    t_proceso* proc = crear_proceso(1, "dummy");
    agregar_proceso(proc);
    
    t_proceso* obtenido = obtener_proceso(1);
    assert(obtenido != NULL);
    assert(obtenido->PID == 1);
    
    int res = finalizar_proceso(1);
    assert(res == 0);
    assert(obtener_proceso(1) == NULL);
}

void test_mmu_traduccion_direcciones() {
    t_proceso* proc = crear_proceso(2, "dummy");
    agregar_proceso(proc);
    
    t_segmento* seg1 = malloc(sizeof(t_segmento));
    seg1->id = 0;
    seg1->base = 10;
    seg1->limite = 50;
    
    t_segmento* seg2 = malloc(sizeof(t_segmento));
    seg2->id = 1;
    seg2->base = 100;
    seg2->limite = 30;
    
    list_add(proc->contexto->tabla_segmentos, seg1);
    list_add(proc->contexto->tabla_segmentos, seg2);
    
    uint32_t dir_fisica_1 = traducir_direccion_logica(proc, 0, 10);
    assert(dir_fisica_1 == 10);
    
    uint32_t dir_fisica_2 = traducir_direccion_logica(proc, 20, 10);
    assert(dir_fisica_2 == 30);
    
    uint32_t dir_fisica_3 = traducir_direccion_logica(proc, 50, 5);
    assert(dir_fisica_3 == 100);
    
    uint32_t dir_fisica_error = traducir_direccion_logica(proc, 90, 5);
    assert(dir_fisica_error == UINT32_MAX);
    
    finalizar_proceso(2);
}

void test_obtener_huecos_y_asignacion() {
    t_memory_stick* stick = malloc(sizeof(t_memory_stick));
    stick->tamanio = 500;
    stick->base_global = 0;
    stick->fd = -1;
    list_add(lista_memory_sticks, stick);
    
    t_proceso* proc = crear_proceso(3, "dummy");
    agregar_proceso(proc);
    
    t_segmento* seg = malloc(sizeof(t_segmento));
    seg->id = 0;
    seg->base = 0;
    seg->limite = 100;
    list_add(proc->contexto->tabla_segmentos, seg);
    
    t_list* huecos = obtener_huecos_libres();
    assert(list_size(huecos) == 1);
    
    t_hueco* hueco = list_get(huecos, 0);
    assert(hueco->base == 100);
    assert(hueco->tamanio == 400);
    list_destroy_and_destroy_elements(huecos, free);
    
    int res = crear_segmento(3, 1, 50);
    assert(res == 0);
    
    t_segmento* seg_nuevo = list_get(proc->contexto->tabla_segmentos, 1);
    assert(seg_nuevo->base == 100);
    assert(seg_nuevo->limite == 50);
    
    finalizar_proceso(3);
}

int main() {
    inicializar_entorno();
    
    test_creacion_y_finalizacion_proceso();
    test_mmu_traduccion_direcciones();
    test_obtener_huecos_y_asignacion();
    
    limpiar_entorno();
    printf("Tests unitarios ejecutados correctamente.\n");
    return 0;
}