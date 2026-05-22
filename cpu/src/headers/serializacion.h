#ifndef CPU_SERIALIZACION_H_
#define CPU_SERIALIZACION_H_

#include "structs.h"
#include <utils/headers/serializacion.h>

t_buffer* serializar_contexto(contexto_ejecucion_t* ctx);

void deserializar_contexto(t_buffer* buffer, contexto_ejecucion_t* ctx);

#endif
