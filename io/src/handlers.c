#include "headers/handlers.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "unistd.h"
#include <sys/select.h>
#include <errno.h>
#include <stdbool.h>

void manejar_sleep(int fd_scheduler, t_paquete* paquete) {
    uint32_t pid, tiempo_ms;
    leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
    leer_de_buffer(paquete->buffer, &tiempo_ms, sizeof(uint32_t));
    eliminar_paquete(paquete);

    log_info(logger, "## PID: %u - Inicio de IO", pid);
    log_info(logger, "## PID: %u - Haciendo sleep por %u milisegundos.", pid, tiempo_ms);

    //usleep recibe microsegundos -> multiplicamos por 1000
    usleep((useconds_t)tiempo_ms * 1000);

    log_info(logger, "## PID: %u - Fin de IO", pid);

    //Responder al Kernel Scheduler
    t_buffer* resp = crear_buffer(sizeof(uint32_t));
    agregar_a_buffer(resp, &pid, sizeof(uint32_t));
    empaquetar(resp, fd_scheduler, OP_IO_FIN);
}

static bool esperar_entrada_o_desconexion(int fd_scheduler) {
    int maximo = (fd_scheduler > STDIN_FILENO) ? fd_scheduler : STDIN_FILENO;

    while (1) {
        fd_set lectura;
        FD_ZERO(&lectura);
        FD_SET(STDIN_FILENO, &lectura);
        FD_SET(fd_scheduler, &lectura);

        int listos = select(maximo + 1, &lectura, NULL, NULL, NULL);
        if (listos < 0) {
            if (errno == EINTR) continue;
            return false;
        }

        if (FD_ISSET(fd_scheduler, &lectura)) return false;
        if (FD_ISSET(STDIN_FILENO, &lectura)) return true;
    }
}

/*STDIN
Paquete recibido: [pid:u32][size:u32]
Respuesta: OP_IO_FIN_STDIN [pid:u32][size:u32][data:size bytes]*/
void manejar_stdin(int fd_scheduler, t_paquete* paquete) {
    uint32_t pid, size;
    leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
    leer_de_buffer(paquete->buffer, &size, sizeof(uint32_t));
    eliminar_paquete(paquete);

    log_info(logger, "## PID: %u - Inicio de IO", pid);
    log_info(logger, "## PID: %u - Ingrese %u caracteres:", pid, size);

    if (!esperar_entrada_o_desconexion(fd_scheduler)) {
        finalizar_por_desconexion_scheduler();
    }

    //Buffer para leer del teclado (size + '\n' + '\0')
    char* line = malloc(size + 2);
    char* buf  = malloc(size);
    memset(buf, '\0', size);

    if (fgets(line, (int)(size + 2), stdin) != NULL) {
        //Eliminar salto de línea
        size_t largo = strlen(line);
        if (largo > 0 && line[largo - 1] == '\n') {
            largo--;
        } else {
            int c;
            while ((c = getchar()) != '\n' && c != EOF) {}
        }

        //Copiar hasta 'size' bytes; el resto queda en '\0' (ya inicializado)
        uint32_t a_copiar = (largo < size) ? (uint32_t)largo : size;
        memcpy(buf, line, a_copiar);
    }
    free(line);

    log_info(logger, "## PID: %u - Fin de IO", pid);

    //Responder con los bytes leídos
    uint32_t payload_size = sizeof(uint32_t) + sizeof(uint32_t) + size;
    t_buffer* resp = crear_buffer(payload_size);
    agregar_a_buffer(resp, &pid, sizeof(uint32_t));
    agregar_a_buffer(resp, &size, sizeof(uint32_t));
    agregar_a_buffer(resp, buf, size);
    empaquetar(resp, fd_scheduler, OP_IO_FIN_STDIN);

    free(buf);
}

/*STDOUT
Paquete recibido: [pid:u32][size:u32][data:size bytes]
Respuesta: OP_IO_FIN [pid:u32]*/
void manejar_stdout(int fd_scheduler, t_paquete* paquete) {
    uint32_t pid, size;
    leer_de_buffer(paquete->buffer, &pid, sizeof(uint32_t));
    leer_de_buffer(paquete->buffer, &size, sizeof(uint32_t));

    char* data = malloc(size + 1);
    leer_de_buffer(paquete->buffer, data, size);
    data[size] = '\0';
    eliminar_paquete(paquete);

    log_info(logger, "## PID: %u - Inicio de IO", pid);

    //Log obligatorio: imprimir el contenido recibido
    log_info(logger, "## PID: %u - %s", pid, data);

    free(data);

    log_info(logger, "## PID: %u - Fin de IO", pid);

    //Responder al Kernel Scheduler
    t_buffer* resp = crear_buffer(sizeof(uint32_t));
    agregar_a_buffer(resp, &pid, sizeof(uint32_t));
    empaquetar(resp, fd_scheduler, OP_IO_FIN);
}
