#ifndef MEMORIA_H_
#define MEMORIA_H_

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <semaphore.h>
#include "headers/main.h"
#include "utils/headers/cod_ops.h"
#include "utils/headers/serializacion.h"
#include "commons/collections/list.h"
#include "commons/collections/dictionary.h"

typedef struct {
    uint32_t id;
    uint32_t base;
    uint32_t limite;
} t_segmento;

typedef struct {
    uint32_t PC, EAX, EBX, ECX, EDX, SI, DI;
    uint8_t AX, BX, CX, DX;
    t_list* tabla_segmentos;
} t_contexto;

typedef struct {
    uint32_t PID;
    char* ruta;
    char** instrucciones;
    int cant_instrucciones;
    t_contexto* contexto;
} t_proceso;

typedef struct {
    int fd;
    uint32_t tamanio;
    uint32_t base_global;
    pthread_mutex_t mutex_operacion;
    sem_t sem_respuesta;
    void* buffer_respuesta;
    bool conectado;
} t_memory_stick;

typedef struct {
    uint32_t base;
    uint32_t tamanio;
} t_hueco;

typedef struct {
    int fd;
    uint32_t tamanio_bloque;
    uint32_t tamanio_total;
    uint32_t cant_bloques;
    uint8_t* bitmap_bloques;
    uint32_t proximo_bloque_libre;
} t_swap;
 
typedef struct {
    uint32_t seg_id;
    uint32_t* bloques;
    uint32_t cant_bloques;
    uint32_t tamanio;
} t_seg_swap_info;

typedef struct {
    t_proceso*  proc;
    t_segmento* seg;
} t_seg_con_proc;

extern t_dictionary* tabla_procesos;
extern t_list* lista_memory_sticks;
extern t_swap* swap_info;

int espacioLibre();
void agregar_proceso(t_proceso* proc);
uint32_t memoria_total_disponible();
int hay_espacio_total(uint32_t tamanio);

t_proceso* crear_proceso(uint32_t pid, char* path);
t_proceso* obtener_proceso(uint32_t pid);
t_contexto* crear_contexto();
int crear_segmento(uint32_t pid, uint32_t seg_id, uint32_t tamanio);

bool ordenar_por_base(void* a, void* b);
t_list* obtener_huecos_libres();
t_hueco* seleccionar_hueco(uint32_t tamanio);
t_hueco* buscar_hueco_best_fit(uint32_t tamanio);
t_hueco* buscar_hueco_worst_fit(uint32_t tamanio);

void compactar_memoria(void);
int leer_bloque_swap(int fd_swap, uint32_t num_bloque, void* buffer);
int escribir_bloque_swap(int fd_swap, uint32_t num_bloque, void* buffer);
int asignar_un_bloque_swap();
void liberar_bloques_swap(uint32_t* bloques, uint32_t cant_bloques);

int suspender_proceso(uint32_t pid);
int dessuspender_proceso(uint32_t pid);
int finalizar_proceso(uint32_t pid);

int liberar_segmento(uint32_t pid, uint32_t seg_id);
void liberar_proceso(t_proceso* proc);
void liberar_contexto(t_contexto* ctx);

#endif