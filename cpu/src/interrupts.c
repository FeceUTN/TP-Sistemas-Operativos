#include "headers/interrupciones.h"
#include "headers/logs.h"
#include <utils/headers/serializacion.h>
#include <utils/headers/cod_ops.h>
#include <stdlib.h>



void interrupts_inicializar(cpu_state_t* cpu) {
    cpu->interrupt_pendiente = false;
    cpu->interrupt_pid = 0;
    pthread_mutex_init(&cpu->mutex_interrupt, NULL);
}

void interrupts_destruir(cpu_state_t* cpu) {
    pthread_mutex_destroy(&cpu->mutex_interrupt);
}

void* hilo_interrupciones(void* arg) {
    interrupt_thread_args_t* datos = (interrupt_thread_args_t*)arg;
    cpu_state_t* cpu = datos->cpu;
    t_log* logger = datos->logger;

    while (1) {
        /* Recv bloqueante: espera una interrupción del scheduler */
        t_paquete* paquete = recibir_paquete(cpu->fd_interrupt);

        if (!paquete) {
            log_error(logger, "Hilo interrupt: conexión cerrada o error");
            break;
        }

        if (paquete->codigo_operacion == OP_INTERRUPT_FIN_QUANTUM) {
            uint32_t pid = buffer_leer_uint32(paquete->buffer);

            pthread_mutex_lock(&cpu->mutex_interrupt);
            cpu->interrupt_pendiente = true;
            cpu->interrupt_pid = pid;
            pthread_mutex_unlock(&cpu->mutex_interrupt);

            log_interrupcion_recibida(logger);
        }

        eliminar_paquete(paquete);
    }

    free(datos);
    return NULL;
}

bool hay_interrupcion_pendiente(cpu_state_t* cpu, uint32_t pid_actual) {
    bool hay = false;

    pthread_mutex_lock(&cpu->mutex_interrupt);
    if (cpu->interrupt_pendiente && cpu->interrupt_pid == pid_actual) {
        hay = true;
        cpu->interrupt_pendiente = false;
    }
    pthread_mutex_unlock(&cpu->mutex_interrupt);

    return hay;
}
