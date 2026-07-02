#include "headers/registros.h"
#include <string.h>
#include <strings.h>



void registros_inicializar(cpu_registros_t* regs) {
    memset(regs, 0, sizeof(cpu_registros_t));
}


static void* _registro_ptr(cpu_registros_t* regs, const char* nombre, int* tamanio) {
    if (strcasecmp(nombre, "PC") == 0) { *tamanio = 4; return &regs->pc; }
    if (strcasecmp(nombre, "AX") == 0) { *tamanio = 1; return &regs->ax; }
    if (strcasecmp(nombre, "BX") == 0) { *tamanio = 1; return &regs->bx; }
    if (strcasecmp(nombre, "CX") == 0) { *tamanio = 1; return &regs->cx; }
    if (strcasecmp(nombre, "DX") == 0) { *tamanio = 1; return &regs->dx; }
    if (strcasecmp(nombre, "EAX") == 0) { *tamanio = 4; return &regs->eax; }
    if (strcasecmp(nombre, "EBX") == 0) { *tamanio = 4; return &regs->ebx; }
    if (strcasecmp(nombre, "ECX") == 0) { *tamanio = 4; return &regs->ecx; }
    if (strcasecmp(nombre, "EDX") == 0) { *tamanio = 4; return &regs->edx; }
    if (strcasecmp(nombre, "SI") == 0) { *tamanio = 4; return &regs->si; }
    if (strcasecmp(nombre, "DI") == 0) { *tamanio = 4; return &regs->di; }
    return NULL;
}

uint32_t registro_obtener_valor(cpu_registros_t* regs, const char* nombre, bool* ok) {
    int tamanio;
    void* ptr = _registro_ptr(regs, nombre, &tamanio);
    if (!ptr) {
        if (ok) *ok = false;
        return 0;
    }
    if (ok) *ok = true;

    if (tamanio == 1) {
        return (uint32_t)(*(uint8_t*)ptr);
    } else {
        return *(uint32_t*)ptr;
    }
}

bool registro_set_valor(cpu_registros_t* regs, const char* nombre, uint32_t valor) {
    int tamanio;
    void* ptr = _registro_ptr(regs, nombre, &tamanio);
    if (!ptr) return false;

    if (tamanio == 1) {
        //trunca a 8 bits
        //Todo revisar aca porque si hay overflow no da error y no nos dariamos cuenta
        *(uint8_t*)ptr = (uint8_t)(valor & 0xFF);
    } else {
        *(uint32_t*)ptr = valor;
    }
    return true;
}

bool registro_es_8bits(const char* nombre) {
    return (strcasecmp(nombre, "AX") == 0 ||
            strcasecmp(nombre, "BX") == 0 ||
            strcasecmp(nombre, "CX") == 0 ||
            strcasecmp(nombre, "DX") == 0);
}
