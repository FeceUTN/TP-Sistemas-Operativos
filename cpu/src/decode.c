#include "headers/decode.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>

typedef struct {
    const char* nombre;
    opcode_instruccion opcode;
} opcode_entry_t;

static const opcode_entry_t tabla_opcodes[] = {
    { "NOOP",         INST_NOOP },
    { "SET",          INST_SET },
    { "SUM",          INST_SUM },
    { "SUB",          INST_SUB },
    { "JNZ",          INST_JNZ },
    { "MOV_IN",       INST_MOV_IN },
    { "MOV_OUT",      INST_MOV_OUT },
    { "COPY_MEM",     INST_COPY_MEM },
    { "MUTEX_CREATE", INST_MUTEX_CREATE },
    { "MUTEX_LOCK",   INST_MUTEX_LOCK },
    { "MUTEX_UNLOCK", INST_MUTEX_UNLOCK },
    { "MEM_ALLOC",    INST_MEM_ALLOC },
    { "MEM_FREE",     INST_MEM_FREE },
    { "SLEEP",        INST_SLEEP },
    { "STDOUT",       INST_STDOUT },
    { "STDIN",        INST_STDIN },
    { "INIT_PROC",    INST_INIT_PROC },
    { "EXIT",         INST_EXIT },
    { NULL,           INST_UNKNOWN }
};

opcode_instruccion string_a_opcode(const char* str) {
    for (int i = 0; tabla_opcodes[i].nombre != NULL; i++) {
        if (strcasecmp(str, tabla_opcodes[i].nombre) == 0) {
            return tabla_opcodes[i].opcode;
        }
    }
    return INST_UNKNOWN;
}

const char* opcode_a_string(opcode_instruccion op) {
    for (int i = 0; tabla_opcodes[i].nombre != NULL; i++) {
        if (tabla_opcodes[i].opcode == op) {
            return tabla_opcodes[i].nombre;
        }
    }
    return "UNKNOWN";
}

instruccion_t decode(const char* linea) {
    instruccion_t inst;
    memset(&inst, 0, sizeof(instruccion_t));

    // Guardar la línea original
    strncpy(inst.instruccion_str, linea, sizeof(inst.instruccion_str) - 1);

    // Copiar la línea para tokenizar (strtok modifica el string)
    char copia[256];
    strncpy(copia, linea, sizeof(copia) - 1);
    copia[sizeof(copia) - 1] = '\0';

    // Primer token: opcode
    char* token = strtok(copia, " \t\n\r");
    if (!token) {
        inst.opcode = INST_UNKNOWN;
        return inst;
    }

    inst.opcode = string_a_opcode(token);

    // Tokens siguientes: argumentos
    inst.argc = 0;
    while (inst.argc < MAX_ARGUMENTOS) {
        token = strtok(NULL, " \t\n\r");
        if (!token) break;
        strncpy(inst.args[inst.argc], token, MAX_LARGO_ARGS - 1);
        inst.args[inst.argc][MAX_LARGO_ARGS - 1] = '\0';
        inst.argc++;
    }

    return inst;
}
