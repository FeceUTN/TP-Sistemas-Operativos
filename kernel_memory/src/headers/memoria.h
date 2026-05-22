#ifndef MEMORIA_H_
#define MEMORIA_H_

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "headers/main.h"
#include "commons/collections/list.h"

int espacioActual;
int espacioLibre();
extern tabla_procesos;

typedef struct {
    uint32_t id;
    uint32_t base;
    uint32_t limite;
} t_segmento;

typedef struct{
    uint32_t PC,EAX, EBX, ECX, EDX, SI, DI;
    uint8_t AX, BX, CX, DX;
    t_list* tabla_segmentos;
} t_contexto;

typedef struct{
    uint32_t PID;
    char* ruta;
    char** instrucciones;
    int cant_instrucciones;
    t_contexto* contexto;
} t_proceso;

#endif