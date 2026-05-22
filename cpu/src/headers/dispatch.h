#ifndef CPU_DISPATCH_H_
#define CPU_DISPATCH_H_

#include "structs.h"
#include <commons/log.h>
#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>

//del memory 
int dispatch_recibir_pid(int fd_dispatch, t_log* logger);

//al scheduler
void dispatch_enviar_syscall(int fd_dispatch, contexto_ejecucion_t* ctx,
                             info_syscall_t* syscall_info, t_log* logger);


void dispatch_enviar_exit(int fd_dispatch, contexto_ejecucion_t* ctx, t_log* logger);


void dispatch_enviar_desalojo(int fd_dispatch, contexto_ejecucion_t* ctx,
                              motivo_desalojo motivo, t_log* logger);

#endif
