#include "headers/memoria.h"

int espacioLibre(){
    int espacioActual = 1024;
    return espacioActual;
}

void agregar_proceso(t_proceso* proc) {
    char pid_str[12];
    snprintf(pid_str, sizeof(pid_str), "%u", proc->PID);
    dictionary_put(tabla_procesos, pid_str, proc);
}

t_proceso* obtener_proceso(uint32_t pid){
    char pid_str[12];
    snprintf(pid_str, sizeof(pid_str), "%u", pid);
    return (t_proceso*) dictionary_get(tabla_procesos, pid_str);
}