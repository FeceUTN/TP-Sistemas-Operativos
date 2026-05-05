#include "headers/operaciones.h"

int cargarInstrucciones(t_proceso* proc){

}

char* obtenerInstruccion(t_proceso* proc){
    if (proc != NULL && proc->contexto->PC < proc->cant_instrucciones) {
        return proc->instrucciones[proc->contexto->PC];
    }
    return NULL;
}

int lectura(uint32_t direccion_logica, size_t size, void* buffer_destino){
    if (size <= 0) {
        return -1;
    }
    return 0;
}

int escritura(uint32_t direccion_logica, size_t size, void* buffer_origen){
    if (size <= 0) {
        return -1;
    }
    return 0;
}