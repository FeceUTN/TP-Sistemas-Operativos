#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <commons/log.h>
#include "headers/structs.h"
#include "headers/decode.h"
#include "headers/registros.h"
#include "headers/mmu.h"
#include "headers/instrucciones.h"
#include "headers/interrupciones.h"
#include "headers/serializacion.h"
#include "headers/dispatch.h"
#include "headers/ciclo_instruccion.h"
#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>

t_log* logger = NULL;

static void inicializar_entorno_test(void) {
    if (logger == NULL) {
        logger = log_create("cpu_tests.log", "CPU_TESTS", false, LOG_LEVEL_INFO);
    }
}

/* Arma "a mano" un paquete respetando el protocolo de utils/serializacion (empaquetar),
 * que espera: [codigo_operacion:uint32][size:uint32][payload]. Se usa para simular,
 * a traves de un socketpair, las respuestas que en la ejecucion real enviarian el
 * Kernel Memory o el Kernel Scheduler. */
static void enviar_paquete_mock(int fd, uint32_t codigo_operacion, void* payload, uint32_t size) {
    send(fd, &codigo_operacion, sizeof(uint32_t), 0);
    send(fd, &size, sizeof(uint32_t), 0);
    if (size > 0) {
        send(fd, payload, size, 0);
    }
}

#include <cspecs/cspec.h>

context(cpu_tests) {
    describe("Pruebas unitarias del modulo de CPU") {

        /* 1. Decode: separacion de opcode y argumentos de una linea de pseudocodigo */
        it("interpreta una instruccion sin argumentos y conserva la linea original") {
            inicializar_entorno_test();

            instruccion_t inst = decode("NOOP");

            should_int(inst.opcode) be equal to(INST_NOOP);
            should_int(inst.argc) be equal to(0);
            should_string(inst.instruccion_str) be equal to("NOOP");
        } end

        it("interpreta una instruccion con argumentos separandolos correctamente") {
            inicializar_entorno_test();

            instruccion_t inst = decode("SET AX 6");

            should_int(inst.opcode) be equal to(INST_SET);
            should_int(inst.argc) be equal to(2);
            should_string(inst.args[0]) be equal to("AX");
            should_string(inst.args[1]) be equal to("6");
        } end

        /* 2. Decode: conversion opcode <-> string, insensible a mayusculas/minusculas */
        it("traduce el nombre de una instruccion a su opcode sin importar mayusculas y detecta instrucciones desconocidas") {
            inicializar_entorno_test();

            should_int(string_a_opcode("mutex_lock")) be equal to(INST_MUTEX_LOCK);
            should_int(string_a_opcode("Sleep")) be equal to(INST_SLEEP);
            should_int(string_a_opcode("INSTRUCCION_INEXISTENTE")) be equal to(INST_UNKNOWN);
            should_string((char*)opcode_a_string(INST_EXIT)) be equal to("EXIT");
        } end

        /* 3. Registros: inicializacion en 0 */
        it("inicializa todos los registros de la CPU en cero") {
            inicializar_entorno_test();

            cpu_registros_t regs;
            memset(&regs, 0xFF, sizeof(regs));
            registros_inicializar(&regs);

            should_int(regs.pc) be equal to(0);
            should_int(regs.eax) be equal to(0);
            should_int(regs.ax) be equal to(0);
            should_int(regs.si) be equal to(0);
            should_int(regs.di) be equal to(0);
        } end

        /* 4. Registros: seteo/obtencion de un registro de proposito general de 32 bits */
        it("setea y obtiene el valor de un registro de 32 bits sin truncarlo") {
            inicializar_entorno_test();

            cpu_registros_t regs;
            registros_inicializar(&regs);

            bool ok_set = registro_set_valor(&regs, "EDX", 123456789);
            should_bool(ok_set) be truthy;

            bool ok_get;
            uint32_t valor = registro_obtener_valor(&regs, "EDX", &ok_get);
            should_bool(ok_get) be truthy;
            should_int(valor) be equal to(123456789);
        } end

        /* 5. Registros: los registros de 8 bits (AX/BX/CX/DX) truncan el valor asignado */
        it("trunca a 8 bits el valor asignado a los registros AX/BX/CX/DX") {
            inicializar_entorno_test();

            cpu_registros_t regs;
            registros_inicializar(&regs);

            registro_set_valor(&regs, "BX", 300);

            bool ok;
            uint32_t valor = registro_obtener_valor(&regs, "BX", &ok);
            should_bool(ok) be truthy;
            should_int(valor) be equal to(300 & 0xFF);
        } end

        /* 6. Registros: distincion entre registros de 8 bits y de 32 bits */
        it("distingue los registros de 8 bits de los registros de proposito general de 32 bits") {
            inicializar_entorno_test();

            should_bool(registro_es_8bits("AX")) be truthy;
            should_bool(registro_es_8bits("dx")) be truthy;
            should_bool(registro_es_8bits("EAX")) be falsey;
            should_bool(registro_es_8bits("SI")) be falsey;
        } end

        /* 7. Registros: manejo de un nombre de registro inexistente */
        it("devuelve error al intentar leer o escribir un registro inexistente") {
            inicializar_entorno_test();

            cpu_registros_t regs;
            registros_inicializar(&regs);

            bool ok_set = registro_set_valor(&regs, "ZX", 10);
            should_bool(ok_set) be falsey;

            bool ok_get;
            registro_obtener_valor(&regs, "ZX", &ok_get);
            should_bool(ok_get) be falsey;
        } end

        /* 8. MMU: traduccion de una direccion logica valida a direccion fisica */
        it("traduce correctamente una direccion logica dentro de los limites del segmento") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.segment_max_size = 100;
            cpu.contexto.pid = 1;

            cpu_segmento_t segmentos[1] = { { .id = 0, .base = 500, .limite = 50 } };
            cpu.contexto.segmentos = segmentos;
            cpu.contexto.cant_segmentos = 1;

            uint32_t dir_fisica;
            bool ok = mmu_traducir_direccion(&cpu, 20, 10, &dir_fisica, logger);

            should_bool(ok) be truthy;
            should_int(dir_fisica) be equal to(520);
        } end

        /* 9. MMU: segmentation fault cuando el segmento solicitado no existe en la tabla */
        it("detecta segmentation fault cuando el segmento solicitado no existe") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.segment_max_size = 100;
            cpu.contexto.pid = 2;
            cpu.contexto.segmentos = NULL;
            cpu.contexto.cant_segmentos = 0;

            uint32_t dir_fisica;
            bool ok = mmu_traducir_direccion(&cpu, 250, 4, &dir_fisica, logger);

            should_bool(ok) be falsey;
        } end

        /* 10. MMU: segmentation fault cuando desplazamiento + tamanio excede el limite del segmento */
        it("detecta segmentation fault cuando el desplazamiento mas el tamanio exceden el limite del segmento") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.segment_max_size = 100;
            cpu.contexto.pid = 3;

            cpu_segmento_t segmentos[1] = { { .id = 0, .base = 0, .limite = 20 } };
            cpu.contexto.segmentos = segmentos;
            cpu.contexto.cant_segmentos = 1;

            uint32_t dir_fisica;
            bool ok = mmu_traducir_direccion(&cpu, 15, 10, &dir_fisica, logger);

            should_bool(ok) be falsey;
        } end

        /* 11. Ejecucion: NOOP consume el ciclo sin alterar el estado de la CPU */
        it("NOOP no modifica ningun registro y continua la ejecucion") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.contexto.registros.eax = 42;

            instruccion_t inst = decode("NOOP");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst, logger);

            should_int(res) be equal to(RESULTADO_CONTINUAR);
            should_int(cpu.contexto.registros.eax) be equal to(42);
        } end

        /* 12. Ejecucion: SET asigna un valor constante a un registro comun */
        it("SET asigna el valor indicado a un registro comun y continua la ejecucion") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));

            instruccion_t inst = decode("SET EBX 15");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst, logger);

            should_int(res) be equal to(RESULTADO_CONTINUAR);
            should_int(cpu.contexto.registros.ebx) be equal to(15);
        } end

        /* 13. Ejecucion: SET sobre PC no debe incrementarse luego en el ciclo de instruccion */
        it("SET sobre el registro PC devuelve PC_MODIFICADO para no incrementarlo despues") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));

            instruccion_t inst = decode("SET PC 8");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst, logger);

            should_int(res) be equal to(RESULTADO_PC_MODIFICADO);
            should_int(cpu.contexto.registros.pc) be equal to(8);
        } end

        /* 14. Ejecucion: SUM suma el registro origen al registro destino */
        it("SUM suma el registro origen al registro destino") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.contexto.registros.eax = 6;
            cpu.contexto.registros.ebx = 2;

            instruccion_t inst = decode("SUM EAX EBX");
            ejecutar_instruccion(&cpu, &inst, logger);

            should_int(cpu.contexto.registros.eax) be equal to(8);
        } end

        /* 15. Ejecucion: SUB resta el registro origen al registro destino */
        it("SUB resta el registro origen al registro destino") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.contexto.registros.eax = 6;
            cpu.contexto.registros.ebx = 2;

            instruccion_t inst = decode("SUB EAX EBX");
            ejecutar_instruccion(&cpu, &inst, logger);

            should_int(cpu.contexto.registros.eax) be equal to(4);
        } end

        /* 16. Ejecucion: JNZ salta al modificar PC cuando el registro es distinto de cero */
        it("JNZ modifica el PC cuando el registro evaluado es distinto de cero") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.contexto.registros.eax = 1;

            instruccion_t inst = decode("JNZ EAX 4");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst, logger);

            should_int(res) be equal to(RESULTADO_PC_MODIFICADO);
            should_int(cpu.contexto.registros.pc) be equal to(4);
        } end

        /* 17. Ejecucion: JNZ no altera el PC cuando el registro evaluado es cero */
        it("JNZ no modifica el PC cuando el registro evaluado es cero") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.contexto.registros.eax = 0;
            cpu.contexto.registros.pc = 1;

            instruccion_t inst = decode("JNZ EAX 4");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst, logger);

            should_int(res) be equal to(RESULTADO_CONTINUAR);
            should_int(cpu.contexto.registros.pc) be equal to(1);
        } end

        /* 18. Ejecucion: EXIT le informa al ciclo de instruccion que el proceso debe finalizar */
        it("EXIT devuelve el resultado de finalizacion de proceso") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));

            instruccion_t inst = decode("EXIT");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst, logger);

            should_int(res) be equal to(RESULTADO_EXIT);
        } end

        /* 19. Ejecucion: una instruccion no reconocida no debe abortar el ciclo de instruccion */
        it("una instruccion desconocida no interrumpe el ciclo de ejecucion") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));

            instruccion_t inst = decode("INSTRUCCION_QUE_NO_EXISTE 1 2");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst, logger);

            should_int(res) be equal to(RESULTADO_CONTINUAR);
        } end

        /* 20. Syscalls: MUTEX_CREATE arma la syscall con el nombre del mutex como argumento */
        it("MUTEX_CREATE prepara la syscall correspondiente con el nombre del mutex") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));

            instruccion_t inst = decode("MUTEX_CREATE MUTEX_1");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst, logger);

            should_int(res) be equal to(RESULTADO_SYSCALL);
            should_int(cpu.ultima_syscall.tipo) be equal to(SYSCALL_MUTEX_CREATE);
            should_int(cpu.ultima_syscall.argc) be equal to(1);
            should_string(cpu.ultima_syscall.args[0]) be equal to("MUTEX_1");
        } end

        /* 21. Syscalls: MUTEX_LOCK y MUTEX_UNLOCK arman su syscall respectiva */
        it("MUTEX_LOCK y MUTEX_UNLOCK preparan sus syscalls respectivas") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));

            instruccion_t inst_lock = decode("MUTEX_LOCK MUTEX_1");
            ejecutar_instruccion(&cpu, &inst_lock, logger);
            should_int(cpu.ultima_syscall.tipo) be equal to(SYSCALL_MUTEX_LOCK);

            instruccion_t inst_unlock = decode("MUTEX_UNLOCK MUTEX_1");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst_unlock, logger);

            should_int(res) be equal to(RESULTADO_SYSCALL);
            should_int(cpu.ultima_syscall.tipo) be equal to(SYSCALL_MUTEX_UNLOCK);
        } end

        /* 22. Syscalls: MEM_ALLOC arma la syscall con el id de segmento y el tamanio pedidos */
        it("MEM_ALLOC prepara la syscall con el id de segmento y el tamanio solicitados") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));

            instruccion_t inst = decode("MEM_ALLOC 0 64");
            ejecutar_instruccion(&cpu, &inst, logger);

            should_int(cpu.ultima_syscall.tipo) be equal to(SYSCALL_MEM_ALLOC);
            should_int(cpu.ultima_syscall.argc) be equal to(2);
            should_string(cpu.ultima_syscall.args[0]) be equal to("0");
            should_string(cpu.ultima_syscall.args[1]) be equal to("64");
        } end

        /* 23. Syscalls: MEM_FREE arma la syscall con el id del segmento a liberar */
        it("MEM_FREE prepara la syscall con el id de segmento a liberar") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));

            instruccion_t inst = decode("MEM_FREE 0");
            ejecutar_instruccion(&cpu, &inst, logger);

            should_int(cpu.ultima_syscall.tipo) be equal to(SYSCALL_MEM_FREE);
            should_string(cpu.ultima_syscall.args[0]) be equal to("0");
        } end

        /* 24. Syscalls: SLEEP arma la syscall con el tiempo de bloqueo pedido */
        it("SLEEP prepara la syscall con el tiempo solicitado") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));

            instruccion_t inst = decode("SLEEP 25000");
            ejecutar_instruccion(&cpu, &inst, logger);

            should_int(cpu.ultima_syscall.tipo) be equal to(SYSCALL_SLEEP);
            should_string(cpu.ultima_syscall.args[0]) be equal to("25000");
        } end

        /* 25. Syscalls: STDOUT y STDIN traducen (Registro Dirección Lógica, Registro Tamaño)
         * con la MMU antes de armar la syscall, ya que Kernel Scheduler necesita la
         * dirección física (no puede traducir direcciones lógicas del proceso). */
        it("STDOUT y STDIN preparan sus syscalls con la direccion fisica traducida y el tamanio") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.segment_max_size = 100;
            cpu_segmento_t segmentos[1] = { { .id = 0, .base = 500, .limite = 50 } };
            cpu.contexto.segmentos = segmentos;
            cpu.contexto.cant_segmentos = 1;

            cpu.contexto.registros.ax = 10; /* dir logica para STDOUT: seg 0, offset 10 */
            cpu.contexto.registros.bx = 4;  /* tamanio */

            instruccion_t inst_out = decode("STDOUT AX BX");
            ejecutar_instruccion(&cpu, &inst_out, logger);
            should_int(cpu.ultima_syscall.tipo) be equal to(SYSCALL_STDOUT);
            should_string(cpu.ultima_syscall.args[0]) be equal to("510"); /* 500+10 */
            should_string(cpu.ultima_syscall.args[1]) be equal to("4");

            cpu.contexto.registros.cx = 20; /* dir logica para STDIN: seg 0, offset 20 */
            cpu.contexto.registros.dx = 8;

            instruccion_t inst_in = decode("STDIN CX DX");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst_in, logger);

            should_int(res) be equal to(RESULTADO_SYSCALL);
            should_int(cpu.ultima_syscall.tipo) be equal to(SYSCALL_STDIN);
            should_string(cpu.ultima_syscall.args[0]) be equal to("520"); /* 500+20 */
            should_string(cpu.ultima_syscall.args[1]) be equal to("8");
        } end

        /* 26. Syscalls: INIT_PROC arma la syscall con el path del script y la prioridad */
        it("INIT_PROC prepara la syscall con el path del script y la prioridad del nuevo proceso") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));

            instruccion_t inst = decode("INIT_PROC proceso1 3");
            ejecutar_instruccion(&cpu, &inst, logger);

            should_int(cpu.ultima_syscall.tipo) be equal to(SYSCALL_INIT_PROC);
            should_string(cpu.ultima_syscall.args[0]) be equal to("proceso1");
            should_string(cpu.ultima_syscall.args[1]) be equal to("3");
        } end

        /* 27. MOV_IN: traduce SI a direccion fisica, la pide a Kernel Memory (mockeado)
         * y guarda el valor recibido en el registro destino */
        it("MOV_IN traduce la direccion logica, la pide a Kernel Memory y guarda el valor recibido en el registro") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.contexto.pid = 10;
            cpu.segment_max_size = 100;
            cpu_segmento_t segmentos[1] = { { .id = 0, .base = 1000, .limite = 100 } };
            cpu.contexto.segmentos = segmentos;
            cpu.contexto.cant_segmentos = 1;
            cpu.contexto.registros.si = 10; /* segmento 0, desplazamiento 10 -> dir fisica 1010 */

            int sock[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock);
            cpu.fd_kernel_memory = sock[0];

            int resultado_km = 0;
            uint32_t valor_leido = 77;
            char payload[sizeof(int) + sizeof(uint32_t)];
            memcpy(payload, &resultado_km, sizeof(int));
            memcpy(payload + sizeof(int), &valor_leido, sizeof(uint32_t));
            enviar_paquete_mock(sock[1], OP_MEMORY_READ_OK, payload, sizeof(payload));

            instruccion_t inst = decode("MOV_IN EAX");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst, logger);

            should_int(res) be equal to(RESULTADO_CONTINUAR);
            should_int(cpu.contexto.registros.eax) be equal to(77);

            t_paquete* pedido = recibir_paquete(sock[1]);
            should_ptr(pedido) not be null;
            should_int(pedido->codigo_operacion) be equal to(OP_MEMORY_READ);

            uint32_t pid_pedido = buffer_leer_uint32(pedido->buffer);
            uint32_t dir_fisica_pedida = buffer_leer_uint32(pedido->buffer);
            uint32_t tam_pedido = buffer_leer_uint32(pedido->buffer);
            should_int(pid_pedido) be equal to(10);
            should_int(dir_fisica_pedida) be equal to(1010);
            should_int(tam_pedido) be equal to(4);

            eliminar_paquete(pedido);
            close(sock[0]);
            close(sock[1]);
        } end

        /* 28. MOV_IN: si la MMU detecta segmentation fault, no debe llegar a consultarse a Kernel Memory */
        it("MOV_IN detecta segmentation fault y no llega a consultar a Kernel Memory cuando la direccion es invalida") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.contexto.pid = 11;
            cpu.segment_max_size = 100;
            cpu.contexto.segmentos = NULL;
            cpu.contexto.cant_segmentos = 0;
            cpu.contexto.registros.si = 500; /* no existe el segmento 5 */

            int sock[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock);
            cpu.fd_kernel_memory = sock[0];

            instruccion_t inst = decode("MOV_IN EAX");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst, logger);

            should_int(res) be equal to(RESULTADO_SEG_FAULT);

            fd_set fds;
            FD_ZERO(&fds);
            FD_SET(sock[1], &fds);
            struct timeval timeout = { 0, 0 };
            int hay_datos = select(sock[1] + 1, &fds, NULL, NULL, &timeout);
            should_int(hay_datos) be equal to(0);

            close(sock[0]);
            close(sock[1]);
        } end

        /* 29. MOV_OUT: traduce DI a direccion fisica y solicita a Kernel Memory la escritura
         * del valor del registro, sin corromper el resto del paquete (PID, dir_fisica,
         * tamanio y el valor deben viajar intactos y en ese orden). */
        it("MOV_OUT traduce la direccion logica de destino y solicita la escritura a Kernel Memory") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.contexto.pid = 12;
            cpu.segment_max_size = 100;
            cpu_segmento_t segmentos[1] = { { .id = 0, .base = 2000, .limite = 100 } };
            cpu.contexto.segmentos = segmentos;
            cpu.contexto.cant_segmentos = 1;
            cpu.contexto.registros.di = 20; /* dir fisica esperada: 2020 */
            cpu.contexto.registros.eax = 99;

            int sock[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock);
            cpu.fd_kernel_memory = sock[0];

            int resultado_km = 0;
            enviar_paquete_mock(sock[1], OP_MEMORY_WRITE_OK, &resultado_km, sizeof(int));

            instruccion_t inst = decode("MOV_OUT EAX");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst, logger);

            should_int(res) be equal to(RESULTADO_CONTINUAR);

            t_paquete* pedido = recibir_paquete(sock[1]);
            should_ptr(pedido) not be null;
            should_int(pedido->codigo_operacion) be equal to(OP_MEMORY_WRITE);

            uint32_t pid_pedido = buffer_leer_uint32(pedido->buffer);
            uint32_t dir_fisica_pedida = buffer_leer_uint32(pedido->buffer);
            uint32_t tam_pedido = buffer_leer_uint32(pedido->buffer);
            uint32_t valor_pedido = buffer_leer_uint32(pedido->buffer);
            should_int(pid_pedido) be equal to(12);
            should_int(dir_fisica_pedida) be equal to(2020);
            should_int(tam_pedido) be equal to(4);
            should_int(valor_pedido) be equal to(99);

            eliminar_paquete(pedido);
            close(sock[0]);
            close(sock[1]);
        } end

        /* 30. COPY_MEM: copia bytes entre dos direcciones logicas via Kernel Memory (mockeado) */
        it("COPY_MEM lee bytes desde el origen y los escribe en el destino a traves de Kernel Memory") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.contexto.pid = 13;
            cpu.segment_max_size = 100;
            cpu_segmento_t segmentos[1] = { { .id = 0, .base = 3000, .limite = 100 } };
            cpu.contexto.segmentos = segmentos;
            cpu.contexto.cant_segmentos = 1;
            cpu.contexto.registros.si = 5;  /* origen: dir fisica 3005 */
            cpu.contexto.registros.di = 50; /* destino: dir fisica 3050 */
            cpu.contexto.registros.ecx = 4; /* tamanio a copiar */

            int sock[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock);
            cpu.fd_kernel_memory = sock[0];

            int resultado_km = 0;
            char datos_leidos[4] = { 'H', 'O', 'L', 'A' };
            char payload_lectura[sizeof(int) + 4];
            memcpy(payload_lectura, &resultado_km, sizeof(int));
            memcpy(payload_lectura + sizeof(int), datos_leidos, 4);
            enviar_paquete_mock(sock[1], OP_MEMORY_READ_OK, payload_lectura, sizeof(payload_lectura));

            uint8_t ack = 1;
            enviar_paquete_mock(sock[1], OP_MEMORY_WRITE_OK, &ack, sizeof(ack));

            instruccion_t inst = decode("COPY_MEM ECX");
            resultado_ejecucion res = ejecutar_instruccion(&cpu, &inst, logger);

            should_int(res) be equal to(RESULTADO_CONTINUAR);

            t_paquete* pedido_lectura = recibir_paquete(sock[1]);
            should_ptr(pedido_lectura) not be null;
            should_int(pedido_lectura->codigo_operacion) be equal to(OP_MEMORY_READ);
            buffer_leer_uint32(pedido_lectura->buffer); /* pid */
            uint32_t dir_fisica_origen = buffer_leer_uint32(pedido_lectura->buffer);
            should_int(dir_fisica_origen) be equal to(3005);
            eliminar_paquete(pedido_lectura);

            t_paquete* pedido_escritura = recibir_paquete(sock[1]);
            should_ptr(pedido_escritura) not be null;
            should_int(pedido_escritura->codigo_operacion) be equal to(OP_MEMORY_WRITE);
            should_int(pedido_escritura->buffer->size) be equal to(4 + 4 + 4 + 4);
            buffer_leer_uint32(pedido_escritura->buffer); /* pid */
            uint32_t dir_fisica_destino = buffer_leer_uint32(pedido_escritura->buffer);
            uint32_t tam_escritura = buffer_leer_uint32(pedido_escritura->buffer);
            should_int(dir_fisica_destino) be equal to(3050);
            should_int(tam_escritura) be equal to(4);
            char datos_escritos[4];
            leer_de_buffer(pedido_escritura->buffer, datos_escritos, 4);
            should_int(memcmp(datos_escritos, datos_leidos, 4)) be equal to(0);
            eliminar_paquete(pedido_escritura);

            close(sock[0]);
            close(sock[1]);
        } end

        /* 31. Interrupciones: se detecta la interrupcion pendiente para el PID correspondiente
         * y se consume (no vuelve a reportarse una segunda vez) */
        it("detecta una interrupcion pendiente para el PID que la solicito y la consume una unica vez") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            interrupts_inicializar(&cpu);

            pthread_mutex_lock(&cpu.mutex_interrupt);
            cpu.interrupt_pendiente = true;
            cpu.interrupt_pid = 5;
            pthread_mutex_unlock(&cpu.mutex_interrupt);

            bool hay = hay_interrupcion_pendiente(&cpu, 5);
            should_bool(hay) be truthy;

            bool hay_de_nuevo = hay_interrupcion_pendiente(&cpu, 5);
            should_bool(hay_de_nuevo) be falsey;

            interrupts_destruir(&cpu);
        } end

        /* 32. Interrupciones: una interrupcion pendiente para otro PID no debe reportarse ni consumirse */
        it("no reporta interrupcion pendiente cuando el PID no coincide con el interrumpido") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            interrupts_inicializar(&cpu);

            pthread_mutex_lock(&cpu.mutex_interrupt);
            cpu.interrupt_pendiente = true;
            cpu.interrupt_pid = 5;
            pthread_mutex_unlock(&cpu.mutex_interrupt);

            bool hay = hay_interrupcion_pendiente(&cpu, 7);
            should_bool(hay) be falsey;

            bool hay_correcta = hay_interrupcion_pendiente(&cpu, 5);
            should_bool(hay_correcta) be truthy;

            interrupts_destruir(&cpu);
        } end

        /* 33. Serializacion: el contexto de ejecucion se reconstruye identico tras serializar y deserializar */
        it("serializa y deserializa el contexto de ejecucion preservando registros y tabla de segmentos") {
            inicializar_entorno_test();

            contexto_ejecucion_t original;
            memset(&original, 0, sizeof(original));
            original.pid = 20;
            original.registros.pc = 5;
            original.registros.ax = 1;
            original.registros.bx = 2;
            original.registros.cx = 3;
            original.registros.dx = 4;
            original.registros.eax = 100;
            original.registros.ebx = 200;
            original.registros.ecx = 300;
            original.registros.edx = 400;
            original.registros.si = 10;
            original.registros.di = 20;
            original.cant_segmentos = 2;
            original.segmentos = malloc(sizeof(cpu_segmento_t) * 2);
            original.segmentos[0] = (cpu_segmento_t){ .id = 0, .base = 0, .limite = 64 };
            original.segmentos[1] = (cpu_segmento_t){ .id = 1, .base = 64, .limite = 128 };

            t_buffer* buffer = serializar_contexto(&original);

            contexto_ejecucion_t copia;
            memset(&copia, 0, sizeof(copia));
            deserializar_contexto(buffer, &copia);

            should_int(copia.pid) be equal to(20);
            should_int(copia.registros.pc) be equal to(5);
            should_int(copia.registros.eax) be equal to(100);
            should_int(copia.registros.si) be equal to(10);
            should_int(copia.cant_segmentos) be equal to(2);
            should_int(copia.segmentos[1].base) be equal to(64);
            should_int(copia.segmentos[1].limite) be equal to(128);

            free(original.segmentos);
            free(copia.segmentos);
            free(buffer->stream);
            free(buffer);
        } end

        /* 34. Dispatch: recepcion correcta del PID enviado por el Kernel Scheduler */
        it("dispatch_recibir_pid obtiene el PID enviado por el Kernel Scheduler") {
            inicializar_entorno_test();

            int sock[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock);

            uint32_t pid_a_enviar = 33;
            enviar_paquete_mock(sock[1], OP_DISPATCH_PROCESO, &pid_a_enviar, sizeof(uint32_t));

            int pid_recibido = dispatch_recibir_pid(sock[0], logger);
            should_int(pid_recibido) be equal to(33);

            close(sock[0]);
            close(sock[1]);
        } end

        /* 35. Dispatch: un codigo de operacion inesperado al pedir el PID debe reportarse como error */
        it("dispatch_recibir_pid devuelve error ante un codigo de operacion inesperado") {
            inicializar_entorno_test();

            int sock[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock);

            uint32_t dato = 0;
            enviar_paquete_mock(sock[1], OP_EXIT_PROCESO, &dato, sizeof(uint32_t));

            int pid_recibido = dispatch_recibir_pid(sock[0], logger);
            should_int(pid_recibido) be equal to(-1);

            close(sock[0]);
            close(sock[1]);
        } end

        /* 36. Dispatch: una syscall se envia junto con el contexto y sus argumentos */
        it("dispatch_enviar_syscall envia el contexto del proceso junto con el tipo y los argumentos de la syscall") {
            inicializar_entorno_test();

            int sock[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock);

            contexto_ejecucion_t ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.pid = 40;

            info_syscall_t syscall_info;
            memset(&syscall_info, 0, sizeof(syscall_info));
            syscall_info.tipo = SYSCALL_SLEEP;
            syscall_info.argc = 1;
            strcpy(syscall_info.args[0], "5000");

            dispatch_enviar_syscall(sock[0], &ctx, &syscall_info, logger);

            t_paquete* paquete = recibir_paquete(sock[1]);
            should_ptr(paquete) not be null;
            should_int(paquete->codigo_operacion) be equal to(OP_SYSCALL);

            contexto_ejecucion_t ctx_recibido;
            memset(&ctx_recibido, 0, sizeof(ctx_recibido));
            deserializar_contexto(paquete->buffer, &ctx_recibido);
            should_int(ctx_recibido.pid) be equal to(40);

            uint8_t tipo_recibido = buffer_leer_uint8(paquete->buffer);
            uint8_t argc_recibido = buffer_leer_uint8(paquete->buffer);
            char* arg0 = buffer_leer_string(paquete->buffer);
            should_int(tipo_recibido) be equal to(SYSCALL_SLEEP);
            should_int(argc_recibido) be equal to(1);
            should_string(arg0) be equal to("5000");

            free(arg0);
            free(ctx_recibido.segmentos);
            eliminar_paquete(paquete);
            close(sock[0]);
            close(sock[1]);
        } end

        /* 37. Dispatch: el fin de proceso por EXIT se envia junto con el contexto final */
        it("dispatch_enviar_exit envia el codigo de operacion de finalizacion junto con el contexto del proceso") {
            inicializar_entorno_test();

            int sock[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock);

            contexto_ejecucion_t ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.pid = 41;

            dispatch_enviar_exit(sock[0], &ctx, logger);

            t_paquete* paquete = recibir_paquete(sock[1]);
            should_ptr(paquete) not be null;
            should_int(paquete->codigo_operacion) be equal to(OP_EXIT_PROCESO);

            contexto_ejecucion_t ctx_recibido;
            memset(&ctx_recibido, 0, sizeof(ctx_recibido));
            deserializar_contexto(paquete->buffer, &ctx_recibido);
            should_int(ctx_recibido.pid) be equal to(41);

            free(ctx_recibido.segmentos);
            eliminar_paquete(paquete);
            close(sock[0]);
            close(sock[1]);
        } end

        /* 38. Dispatch: el desalojo se envia junto con el contexto y el motivo correspondiente */
        it("dispatch_enviar_desalojo envia el motivo del desalojo junto con el contexto del proceso") {
            inicializar_entorno_test();

            int sock[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock);

            contexto_ejecucion_t ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.pid = 42;

            dispatch_enviar_desalojo(sock[0], &ctx, MOTIVO_SEG_FAULT, logger);

            t_paquete* paquete = recibir_paquete(sock[1]);
            should_ptr(paquete) not be null;
            should_int(paquete->codigo_operacion) be equal to(OP_DESALOJO);

            contexto_ejecucion_t ctx_recibido;
            memset(&ctx_recibido, 0, sizeof(ctx_recibido));
            deserializar_contexto(paquete->buffer, &ctx_recibido);
            should_int(ctx_recibido.pid) be equal to(42);

            uint8_t motivo_recibido = buffer_leer_uint8(paquete->buffer);
            should_int(motivo_recibido) be equal to(MOTIVO_SEG_FAULT);

            free(ctx_recibido.segmentos);
            eliminar_paquete(paquete);
            close(sock[0]);
            close(sock[1]);
        } end

        /* 39. Fetch: se solicita al Kernel Memory la instruccion correspondiente al PC actual */
        it("fetch solicita la instruccion correspondiente al PC actual y la devuelve") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.contexto.pid = 50;
            cpu.contexto.registros.pc = 3;

            int sock[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock);
            cpu.fd_kernel_memory = sock[0];

            const char* instruccion_esperada = "SUM AX BX";
            uint32_t len = strlen(instruccion_esperada) + 1;
            char* payload = malloc(sizeof(uint32_t) + len);
            memcpy(payload, &len, sizeof(uint32_t));
            memcpy(payload + sizeof(uint32_t), instruccion_esperada, len);
            enviar_paquete_mock(sock[1], OP_INSTRUCCION_OK, payload, sizeof(uint32_t) + len);
            free(payload);

            char* instruccion = fetch(&cpu, logger);
            should_ptr(instruccion) not be null;
            should_string(instruccion) be equal to("SUM AX BX");

            t_paquete* pedido = recibir_paquete(sock[1]);
            should_ptr(pedido) not be null;
            should_int(pedido->codigo_operacion) be equal to(OP_FETCH_INSTRUCCION);
            uint32_t pid_pedido = buffer_leer_uint32(pedido->buffer);
            uint32_t pc_pedido = buffer_leer_uint32(pedido->buffer);
            should_int(pid_pedido) be equal to(50);
            should_int(pc_pedido) be equal to(3);

            free(instruccion);
            eliminar_paquete(pedido);
            close(sock[0]);
            close(sock[1]);
        } end

        /* 40. Fetch: si se pierde la conexion con Kernel Memory, se debe abortar el ciclo sin abortar el proceso CPU */
        it("fetch devuelve NULL cuando se pierde la conexion con Kernel Memory") {
            inicializar_entorno_test();

            cpu_state_t cpu;
            memset(&cpu, 0, sizeof(cpu_state_t));
            cpu.contexto.pid = 51;

            int sock[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock);
            cpu.fd_kernel_memory = sock[0];
            close(sock[1]); /* simula la caida de Kernel Memory antes de responder */

            char* instruccion = fetch(&cpu, logger);
            should_ptr(instruccion) be null;

            close(sock[0]);
        } end

    } end
}
