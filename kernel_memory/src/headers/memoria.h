#ifndef MEMORIA_H_
#define MEMORIA_H_

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "headers/main.h"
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
} t_memory_stick;

typedef struct {
    uint32_t base;
    uint32_t tamanio;
} t_hueco;

extern t_dictionary* tabla_procesos;
extern t_list* lista_memory_sticks;

int espacioLibre();
void agregar_proceso(t_proceso* proc);
uint32_t memoria_total_disponible();
int hay_espacio_total(uint32_t tamanio);

t_proceso* obtener_proceso(uint32_t pid);
t_contexto* crear_contexto();
int crear_segmento(uint32_t pid, uint32_t seg_id, uint32_t tamanio);

bool ordenar_por_base(void* a, void* b);
t_list* obtener_huecos_libres();
t_hueco* seleccionar_hueco(uint32_t tamanio);
t_hueco* buscar_hueco_best_fit(uint32_t tamanio);
t_hueco* buscar_hueco_worst_fit(uint32_t tamanio);
void compactar_memoria(void);

int liberar_segmento(uint32_t pid, uint32_t seg_id);
void liberar_proceso(t_proceso* proc);
void liberar_contexto(t_contexto* ctx);

#endif