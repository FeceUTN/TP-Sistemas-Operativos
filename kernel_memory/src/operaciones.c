#include "headers/operaciones.h"

int cargarInstrucciones(t_proceso* proc) {
    FILE* archivo = fopen(proc->ruta, "r");
    if (archivo == NULL) return -1;

    char* linea = NULL;
    size_t capacidad = 0;
    ssize_t leidos;

    proc->instrucciones = NULL;
    proc->cant_instrucciones = 0;

    while ((leidos = getline(&linea, &capacidad, archivo)) != -1) {
        if (leidos > 0 && linea[leidos - 1] == '\n') {
            linea[leidos - 1] = '\0';
        }

        char** temporal = realloc(proc->instrucciones, sizeof(char*) * (proc->cant_instrucciones + 1));
        if (temporal == NULL) {
            fclose(archivo);
            free(linea);
            return -1;
        }
        
        proc->instrucciones = temporal;
        proc->instrucciones[proc->cant_instrucciones] = strdup(linea);
        proc->cant_instrucciones++;
    }

    free(linea);
    fclose(archivo);
    return 0;
}

char* obtenerInstruccion(t_proceso* proc){
    if (proc != NULL && proc->contexto->PC < proc->cant_instrucciones) {
        return proc->instrucciones[proc->contexto->PC];
    }
    return NULL;
}

void enviar_instrucciones_proceso(int cliente_fd, t_proceso* proceso, int cod_op) {
    uint32_t tamanio_total = sizeof(uint32_t);

    for (int i = 0; i < proceso->cant_instrucciones; i++) {
        tamanio_total += sizeof(uint32_t) + strlen(proceso->instrucciones[i]) + 1;
    }

    t_buffer* buffer = crear_buffer(tamanio_total);

    uint32_t cantidad = (uint32_t) proceso->cant_instrucciones;
    agregar_a_buffer(buffer, &cantidad, sizeof(uint32_t));

    for (int i = 0; i < proceso->cant_instrucciones; i++) {
        uint32_t len = strlen(proceso->instrucciones[i]) + 1;
        agregar_a_buffer(buffer, &len, sizeof(uint32_t));
        agregar_a_buffer(buffer, proceso->instrucciones[i], len);
    }

    empaquetar(buffer, cliente_fd, cod_op);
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