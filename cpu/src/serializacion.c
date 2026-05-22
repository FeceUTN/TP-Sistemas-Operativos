#include "headers/serializacion.h"
#include <string.h>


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
}
