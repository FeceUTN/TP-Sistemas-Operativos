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

t_paquete* recibir_paquete(int cliente_fd);

#endif