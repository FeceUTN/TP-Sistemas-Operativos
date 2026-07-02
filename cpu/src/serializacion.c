#include "headers/serializacion.h"
#include <string.h>
#include <stdlib.h>


t_buffer* serializar_contexto(contexto_ejecucion_t* ctx) {
    t_buffer* buffer = crear_buffer_dinamico();

    buffer_agregar_uint32(buffer, ctx->pid);
    buffer_agregar_uint32(buffer, ctx->registros.pc);

    buffer_agregar_uint8(buffer, ctx->registros.ax);
    buffer_agregar_uint8(buffer, ctx->registros.bx);
    buffer_agregar_uint8(buffer, ctx->registros.cx);
    buffer_agregar_uint8(buffer, ctx->registros.dx);

    buffer_agregar_uint32(buffer, ctx->registros.eax);
    buffer_agregar_uint32(buffer, ctx->registros.ebx);
    buffer_agregar_uint32(buffer, ctx->registros.ecx);
    buffer_agregar_uint32(buffer, ctx->registros.edx);

    buffer_agregar_uint32(buffer, ctx->registros.si);
    buffer_agregar_uint32(buffer, ctx->registros.di);

    buffer_agregar_uint32(buffer, ctx->cant_segmentos);
    for (uint32_t i = 0; i < ctx->cant_segmentos; i++) {
        buffer_agregar_uint32(buffer, ctx->segmentos[i].id);
        buffer_agregar_uint32(buffer, ctx->segmentos[i].base);
        buffer_agregar_uint32(buffer, ctx->segmentos[i].limite);
    }

    return buffer;
}

void deserializar_contexto(t_buffer* buffer, contexto_ejecucion_t* ctx) {
    ctx->pid = buffer_leer_uint32(buffer);
    ctx->registros.pc = buffer_leer_uint32(buffer);

    ctx->registros.ax = buffer_leer_uint8(buffer);
    ctx->registros.bx = buffer_leer_uint8(buffer);
    ctx->registros.cx = buffer_leer_uint8(buffer);
    ctx->registros.dx = buffer_leer_uint8(buffer);

    ctx->registros.eax = buffer_leer_uint32(buffer);
    ctx->registros.ebx = buffer_leer_uint32(buffer);
    ctx->registros.ecx = buffer_leer_uint32(buffer);
    ctx->registros.edx = buffer_leer_uint32(buffer);

    ctx->registros.si = buffer_leer_uint32(buffer);
    ctx->registros.di = buffer_leer_uint32(buffer);

    free(ctx->segmentos);
    ctx->segmentos = NULL;

    ctx->cant_segmentos = buffer_leer_uint32(buffer);
    if (ctx->cant_segmentos > 0) {
        ctx->segmentos = malloc(sizeof(cpu_segmento_t) * ctx->cant_segmentos);
        for (uint32_t i = 0; i < ctx->cant_segmentos; i++) {
            ctx->segmentos[i].id     = buffer_leer_uint32(buffer);
            ctx->segmentos[i].base   = buffer_leer_uint32(buffer);
            ctx->segmentos[i].limite = buffer_leer_uint32(buffer);
        }
    }
}
