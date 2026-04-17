#ifndef CONEXION_H_
#define CONEXION_H_

extern t_config* config;
extern t_log* logger;

int iniciar_conexion_kmem(char* ip, long puerto);

#endif