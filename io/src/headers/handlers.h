#ifndef HANDLERS_H_
#define HANDLERS_H_

#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>
#include "commons/log.h"

extern t_log* logger;

/*Cada función recibe el fd del Kernel Scheduler y el paquete ya recibido
Ejecutan la operación y le responden al Kernel*/
void manejar_sleep (int fd_scheduler, t_paquete* paquete);
void manejar_stdin (int fd_scheduler, t_paquete* paquete);
void manejar_stdout(int fd_scheduler, t_paquete* paquete);

void finalizar_por_desconexion_scheduler(void);

#endif
