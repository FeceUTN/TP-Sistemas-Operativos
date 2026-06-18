#ifndef SERIALIZACION_H_
#define SERIALIZACION_H_

#include<stdint.h>
#include<commons/log.h>
#include<commons/config.h>
#include<commons/string.h>
#include<stdio.h>
#include<stdlib.h>
#include<signal.h>
#include<unistd.h>
#include<sys/socket.h>
#include<sys/types.h>
#include<netdb.h>
#include <string.h>

typedef struct{
    uint32_t size;
    uint32_t offset;
    void* stream;
}t_buffer;

typedef struct{
    uint8_t codigo_operacion;
    t_buffer* buffer;
}t_paquete;

typedef struct{
    char* path; //path del proceso
    int prioridad;
}t_paquete_proceso;

t_paquete* recibir_paquete(int cliente_fd);
void empaquetar(t_buffer* buffer,int cliente_fd, int cod_op);
void eliminar_paquete(t_paquete* paquete);
t_paquete_proceso* desempaquetar_proceso(t_paquete* paquete);

t_buffer* crear_buffer(uint32_t size);
void agregar_a_buffer(t_buffer* buffer,void* dato,uint32_t size);
void leer_de_buffer(t_buffer* buffer,void* destino,uint32_t size);

t_buffer* crear_buffer_dinamico(void);
void buffer_agregar_uint8(t_buffer* buffer, uint8_t valor);
void buffer_agregar_uint32(t_buffer* buffer, uint32_t valor);
void buffer_agregar_string(t_buffer* buffer, const char* string);
uint8_t buffer_leer_uint8(t_buffer* buffer);
uint32_t buffer_leer_uint32(t_buffer* buffer);
char* buffer_leer_string(t_buffer* buffer);

t_buffer* serializar_contexto(contexto_ejecucion_t* ctx);
void deserializar_contexto(t_buffer* buffer, contexto_ejecucion_t* ctx);

#endif