#include <utils/headers/conexiones.h>

int iniciar_servidor(long puerto) {
    struct addrinfo hints, *servinfo;
    int err;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    char port_str[16]; // Buffer un poco más grande por seguridad
    snprintf(port_str, sizeof(port_str), "%ld", puerto);

    // 1. IMPORTANTE: Chequear error de getaddrinfo
    err = getaddrinfo(NULL, port_str, &hints, &servinfo);
    if (err != 0) {
        fprintf(stderr, "getaddrinfo error: %s\n", gai_strerror(err));
        return -1;
    }

    // 2. Crear el socket
    int fd_escucha = socket(servinfo->ai_family,
                            servinfo->ai_socktype,
                            servinfo->ai_protocol);
    
    if (fd_escucha == -1) {
        perror("socket");
        freeaddrinfo(servinfo);
        return -1;
    }

    // 3. Configurar SO_REUSEADDR para que libere el puerto al cerrar
    // Usamos SO_REUSEADDR en lugar de SO_REUSEPORT
    int yes = 1;
    if (setsockopt(fd_escucha, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(int)) == -1) {
        perror("setsockopt");
        close(fd_escucha);
        freeaddrinfo(servinfo);
        return -1;
    }

    // 4. Bind
    if (bind(fd_escucha, servinfo->ai_addr, servinfo->ai_addrlen) == -1) {
        perror("bind");
        close(fd_escucha);
        freeaddrinfo(servinfo);
        return -1;
    }

    // Ya no necesitamos servinfo
    freeaddrinfo(servinfo);

    // 5. Listen
    if (listen(fd_escucha, SOMAXCONN) == -1) {
        perror("listen");
        close(fd_escucha);
        return -1;
    }

    return fd_escucha;
}

int esperar_cliente(int socket_servidor) {
    // Aceptamos un nuevo cliente
    // Nota: accept puede fallar, pero devolvemos -1 para que lo maneje el caller
    int socket_cliente = accept(socket_servidor, NULL, NULL);
    if (socket_cliente == -1) {
        perror("accept");
    }
    return socket_cliente;
}

int crear_conexion(char* ip, long puerto) {
    struct addrinfo hints, *server_info;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%ld", puerto);

    int rv = getaddrinfo(ip, port_str, &hints, &server_info);
    if (rv != 0) {
        fprintf(stderr, "getaddrinfo error: %s\n", gai_strerror(rv));
        return -1;
    }

    int socket_cliente = socket(server_info->ai_family,
                                server_info->ai_socktype,
                                server_info->ai_protocol);

    if (socket_cliente == -1) {
        perror("socket");
        freeaddrinfo(server_info);
        return -1;
    }

    // Conectar
    if (connect(socket_cliente, server_info->ai_addr, server_info->ai_addrlen) == -1) {
        perror("connect");
        freeaddrinfo(server_info);
        close(socket_cliente); // <--- IMPORTANTE: Cerrar el socket si falla connect
        return -1;
    }

    freeaddrinfo(server_info);

    return socket_cliente;
}