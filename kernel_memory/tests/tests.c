#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <sys/socket.h>
#include <commons/log.h>
#include <commons/config.h>
#include "headers/memoria.h"
#include "headers/operaciones.h"
#include "headers/coordinacion.h"
#include <cspecs/cspec.h>

t_log* logger;
t_config* config;
long puerto_escucha = 0;
t_dictionary* tabla_procesos;
t_list* lista_memory_sticks;
int fd_KScheduler = -1;
t_swap* swap_info = NULL;

bool flag_memoria_corrupta = false;
bool flag_compactacion_solicitada = false;
int mock_swap_fd = -1;

pthread_mutex_t mutex_tabla_procesos;
pthread_mutex_t mutex_lista_sticks;
pthread_mutex_t mutex_swap_info;
pthread_mutex_t mutex_compactacion;

void inicializar_entorno() {
    FILE* f = fopen("test.cfg", "w");
    fputs("SEGMENT_MAX_SIZE=256\nALLOCATION_STRATEGY=BEST\nPATH_SCRIPTS=./\n", f);
    fclose(f);

    config = config_create("test.cfg");
    logger = log_create("test.log", "TEST", 0, LOG_LEVEL_DEBUG);
    
    tabla_procesos = dictionary_create();
    lista_memory_sticks = list_create();
    
    pthread_mutex_init(&mutex_tabla_procesos, NULL);
    pthread_mutex_init(&mutex_lista_sticks, NULL);
    pthread_mutex_init(&mutex_swap_info, NULL);
    pthread_mutex_init(&mutex_compactacion, NULL);
    
    flag_memoria_corrupta = false;
    flag_compactacion_solicitada = false;

    swap_info = malloc(sizeof(t_swap));
    swap_info->tamanio_bloque = 64;
    swap_info->tamanio_total = 1024;
    swap_info->cant_bloques = 16;
    swap_info->bitmap_bloques = calloc(16, sizeof(uint8_t));
    swap_info->proximo_bloque_libre = 0;
    
    int sock[2];
    socketpair(AF_UNIX, SOCK_STREAM, 0, sock);
    swap_info->fd = sock[0];
    mock_swap_fd = sock[1];
}

void limpiar_entorno() {
    log_destroy(logger);
    config_destroy(config);
    dictionary_destroy(tabla_procesos);
    list_destroy_and_destroy_elements(lista_memory_sticks, free);
    remove("test.cfg");
    remove("test.log");
    
    if (swap_info != NULL) {
        if (swap_info->fd >= 0) close(swap_info->fd);
        if (swap_info->bitmap_bloques != NULL) free(swap_info->bitmap_bloques);
        free(swap_info);
        swap_info = NULL;
    }
    if (mock_swap_fd >= 0) {
        close(mock_swap_fd);
        mock_swap_fd = -1;
    }
}

context(kernel_memory_tests) {
    describe("Pruebas unitarias del modulo de memoria") {
        
        before {
            inicializar_entorno();
        } end

        after {
            limpiar_entorno();
        } end

        it("creacion y finalizacion de proceso") {
            t_proceso* proc = crear_proceso(1, "dummy");
            agregar_proceso(proc);
            
            t_proceso* obtenido = obtener_proceso(1);
            should_ptr(obtenido) not be null;
            should_int(obtenido->PID) be equal to(1);
            
            int res = finalizar_proceso(1);
            should_int(res) be equal to(0);
            should_ptr(obtener_proceso(1)) be null;
        } end

        it("traduccion de direcciones mediante MMU") {
            t_proceso* proc = crear_proceso(2, "dummy");
            agregar_proceso(proc);
            
            t_segmento* seg1 = malloc(sizeof(t_segmento));
            seg1->id = 0;
            seg1->base = 10;
            seg1->limite = 50;
            
            t_segmento* seg2 = malloc(sizeof(t_segmento));
            seg2->id = 1;
            seg2->base = 100;
            seg2->limite = 30;
            
            list_add(proc->contexto->tabla_segmentos, seg1);
            list_add(proc->contexto->tabla_segmentos, seg2);
            
            uint32_t dir_fisica_1 = traducir_direccion_logica(proc, 0, 10);
            should_int(dir_fisica_1) be equal to(10);
            
            uint32_t dir_fisica_2 = traducir_direccion_logica(proc, 20, 10);
            should_int(dir_fisica_2) be equal to(30);
            
            uint32_t dir_fisica_3 = traducir_direccion_logica(proc, 50, 5);
            should_int(dir_fisica_3) be equal to(100);
            
            uint32_t dir_fisica_error = traducir_direccion_logica(proc, 90, 5);
            should_int(dir_fisica_error) be equal to(UINT32_MAX);
            
            finalizar_proceso(2);
        } end

        it("obtencion de huecos y asignacion") {
            t_memory_stick* stick = malloc(sizeof(t_memory_stick));
            stick->tamanio = 500;
            stick->base_global = 0;
            stick->fd = -1;
            list_add(lista_memory_sticks, stick);
            
            t_proceso* proc = crear_proceso(3, "dummy");
            agregar_proceso(proc);
            
            t_segmento* seg = malloc(sizeof(t_segmento));
            seg->id = 0;
            seg->base = 0;
            seg->limite = 100;
            list_add(proc->contexto->tabla_segmentos, seg);
            
            t_list* huecos = obtener_huecos_libres();
            should_int(list_size(huecos)) be equal to(1);
            
            t_hueco* hueco = list_get(huecos, 0);
            should_int(hueco->base) be equal to(100);
            should_int(hueco->tamanio) be equal to(400);
            list_destroy_and_destroy_elements(huecos, free);
            
            int res = crear_segmento(3, 1, 50);
            should_int(res) be equal to(0);
            
            t_segmento* seg_nuevo = list_get(proc->contexto->tabla_segmentos, 1);
            should_int(seg_nuevo->base) be equal to(100);
            should_int(seg_nuevo->limite) be equal to(50);
            
            finalizar_proceso(3);
        } end

        it("inicializacion de contexto de ejecucion en 0") {
            t_proceso* proc = crear_proceso(4, "dummy");
            agregar_proceso(proc);
            
            should_int(proc->contexto->PC) be equal to(0);
            should_int(proc->contexto->EAX) be equal to(0);
            should_int(proc->contexto->EBX) be equal to(0);
            should_int(proc->contexto->ECX) be equal to(0);
            should_int(proc->contexto->EDX) be equal to(0);
            should_int(proc->contexto->SI) be equal to(0);
            should_int(proc->contexto->DI) be equal to(0);
            should_int(proc->contexto->AX) be equal to(0);
            should_int(proc->contexto->BX) be equal to(0);
            should_int(proc->contexto->CX) be equal to(0);
            should_int(proc->contexto->DX) be equal to(0);
            should_ptr(proc->contexto->tabla_segmentos) not be null;
            
            finalizar_proceso(4);
        } end

        it("seleccion de huecos con estrategia BEST FIT") {
            t_memory_stick* stick = malloc(sizeof(t_memory_stick));
            stick->tamanio = 1000;
            stick->base_global = 0;
            stick->fd = -1;
            list_add(lista_memory_sticks, stick);
            
            t_proceso* proc = crear_proceso(5, "dummy");
            agregar_proceso(proc);
            
            t_segmento* seg1 = malloc(sizeof(t_segmento));
            seg1->id = 0;
            seg1->base = 0;
            seg1->limite = 100;
            list_add(proc->contexto->tabla_segmentos, seg1);
            
            t_segmento* seg2 = malloc(sizeof(t_segmento));
            seg2->id = 1;
            seg2->base = 300;
            seg2->limite = 200;
            list_add(proc->contexto->tabla_segmentos, seg2);
            
            crear_segmento(5, 2, 50);
            
            t_segmento* seg_nuevo = list_get(proc->contexto->tabla_segmentos, 2);
            should_int(seg_nuevo->base) be equal to(100);
            
            finalizar_proceso(5);
        } end

        it("eliminacion de segmento y liberacion de espacio") {
            t_memory_stick* stick = malloc(sizeof(t_memory_stick));
            stick->tamanio = 500;
            stick->base_global = 0;
            stick->fd = -1;
            list_add(lista_memory_sticks, stick);
            
            t_proceso* proc = crear_proceso(6, "dummy");
            agregar_proceso(proc);
            
            crear_segmento(6, 0, 100);
            crear_segmento(6, 1, 100);
            
            should_int(list_size(proc->contexto->tabla_segmentos)) be equal to(2);
            
            liberar_segmento(6, 0);
            
            should_int(list_size(proc->contexto->tabla_segmentos)) be equal to(1);
            
            t_list* huecos = obtener_huecos_libres();
            should_int(list_size(huecos)) be equal to(2);
            
            list_destroy_and_destroy_elements(huecos, free);
            finalizar_proceso(6);
        } end

        it("deteccion de necesidad de compactacion") {
            t_memory_stick* stick = malloc(sizeof(t_memory_stick));
            stick->tamanio = 300;
            stick->base_global = 0;
            stick->fd = -1;
            list_add(lista_memory_sticks, stick);
            
            int sock[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock);
            fd_KScheduler = sock[0];
            
            t_proceso* proc = crear_proceso(7, "dummy");
            agregar_proceso(proc);
            
            crear_segmento(7, 0, 100);
            crear_segmento(7, 1, 100);
            liberar_segmento(7, 0);
            
            uint8_t op_err = 99; uint32_t sz_0 = 0;
            send(sock[1], &op_err, sizeof(uint8_t), 0);
            send(sock[1], &sz_0, sizeof(uint32_t), 0);
            
            int res = crear_segmento(7, 2, 150);
            should_int(res) be equal to(-1);
            
            uint8_t op_enviada;
            recv(sock[1], &op_enviada, sizeof(uint8_t), 0);
            should_bool(op_enviada > 0) be truthy;
            
            close(sock[0]);
            close(sock[1]);
            fd_KScheduler = -1;
            finalizar_proceso(7);
        } end

        it("suspension de proceso a SWAP") {
            int sock_stick[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock_stick);
            
            t_memory_stick* stick = malloc(sizeof(t_memory_stick));
            stick->tamanio = 500;
            stick->base_global = 0;
            stick->fd = sock_stick[0];
            list_add(lista_memory_sticks, stick);
            
            t_proceso* proc = crear_proceso(8, "dummy");
            agregar_proceso(proc);
            
            t_segmento* seg = malloc(sizeof(t_segmento));
            seg->id = 0;
            seg->base = 10;
            seg->limite = 64;
            list_add(proc->contexto->tabla_segmentos, seg);
            
            uint8_t op_ok = 1; uint32_t sz_64 = 64; char buf_lec[64] = {0};
            send(sock_stick[1], &op_ok, sizeof(uint8_t), 0);
            send(sock_stick[1], &sz_64, sizeof(uint32_t), 0);
            send(sock_stick[1], buf_lec, 64, 0);
            
            uint32_t sz_0 = 0;
            send(mock_swap_fd, &op_ok, sizeof(uint8_t), 0);
            send(mock_swap_fd, &sz_0, sizeof(uint32_t), 0);
            
            int res = suspender_proceso(8);
            should_int(res) be equal to(0);
            
            should_int(list_size(proc->contexto->tabla_segmentos)) be equal to(1);
            
            t_segmento* seg_modificado = list_get(proc->contexto->tabla_segmentos, 0);
            should_int(seg_modificado->base) be equal to(0);
            should_int(seg_modificado->limite) be equal to(0);
            
            close(sock_stick[0]);
            close(sock_stick[1]);
            finalizar_proceso(8);
        } end

        it("des-suspension de proceso desde SWAP") {
            t_memory_stick* stick = malloc(sizeof(t_memory_stick));
            stick->tamanio = 500;
            stick->base_global = 0;
            stick->fd = -1;
            list_add(lista_memory_sticks, stick);
            
            t_proceso* proc = crear_proceso(9, "dummy");
            agregar_proceso(proc);
            
            char pid_str[12];
            snprintf(pid_str, sizeof(pid_str), "9_swap");
            t_dictionary* dummy_swap_dict = dictionary_create();
            dictionary_put(tabla_procesos, pid_str, dummy_swap_dict);
            
            dessuspender_proceso(9);
            
            bool exists_in_dict = dictionary_has_key(tabla_procesos, pid_str);
            should_bool(exists_in_dict) be falsey;
            
            finalizar_proceso(9);
        } end

        it("lectura y escritura abarcando multiples memory sticks") {
            int sock1[2], sock2[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock1);
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock2);
            
            t_memory_stick* stick1 = malloc(sizeof(t_memory_stick));
            stick1->tamanio = 100;
            stick1->base_global = 0;
            stick1->fd = sock1[0];
            list_add(lista_memory_sticks, stick1);
            
            t_memory_stick* stick2 = malloc(sizeof(t_memory_stick));
            stick2->tamanio = 100;
            stick2->base_global = 100;
            stick2->fd = sock2[0];
            list_add(lista_memory_sticks, stick2);
            
            uint8_t op_ok = 1; uint32_t sz_0 = 0;
            send(sock1[1], &op_ok, sizeof(uint8_t), 0); send(sock1[1], &sz_0, sizeof(uint32_t), 0);
            send(sock2[1], &op_ok, sizeof(uint8_t), 0); send(sock2[1], &sz_0, sizeof(uint32_t), 0);
            
            char* buffer_escritura = malloc(50);
            memset(buffer_escritura, 'A', 50);
            int res_escritura = escribir_en_sticks(80, 50, buffer_escritura);
            should_int(res_escritura) be equal to(0);
            
            uint32_t sz_20 = 20; char p1[20] = {0};
            send(sock1[1], &op_ok, sizeof(uint8_t), 0); send(sock1[1], &sz_20, sizeof(uint32_t), 0); send(sock1[1], p1, 20, 0);
            uint32_t sz_30 = 30; char p2[30] = {0};
            send(sock2[1], &op_ok, sizeof(uint8_t), 0); send(sock2[1], &sz_30, sizeof(uint32_t), 0); send(sock2[1], p2, 30, 0);
            
            char* buffer_lectura = malloc(50);
            int res_lectura = leer_de_sticks(80, 50, buffer_lectura);
            should_int(res_lectura) be equal to(0);
            
            free(buffer_escritura);
            free(buffer_lectura);
            close(sock1[0]); close(sock1[1]);
            close(sock2[0]); close(sock2[1]);
        } end

        it("notificacion de memoria corrupta por desconexion de stick") {
            int sock[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sock);
            fd_KScheduler = sock[0];
            
            notificar_memoria_corrupta();
            
            uint8_t op_enviada = 0;
            recv(sock[1], &op_enviada, sizeof(uint8_t), 0);

            should_bool(op_enviada > 0) be truthy;
            
            close(sock[0]);
            close(sock[1]);
            fd_KScheduler = -1;
        } end
    } end
}