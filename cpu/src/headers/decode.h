#ifndef CPU_DECODE_H_
#define CPU_DECODE_H_

#include "structs.h"

instruccion_t decode(const char* linea);


opcode_instruccion string_a_opcode(const char* str);


const char* opcode_a_string(opcode_instruccion op);

#endif
