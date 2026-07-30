#!/bin/bash

export RED='\033[0;31m'
export GREEN='\033[0;32m'
export YELLOW='\033[1;33m'
export BLUE='\033[0;34m'
export NC='\033[0m'

cleanup() {
    echo -e "\n${RED}=== Deteniendo todos los módulos ===${NC}"
    killall -9 kernel_memory kernel_scheduler swap memory_stick cpu io 2>/dev/null
    rm -f /tmp/tp_so_swapfile.bin 2>/dev/null
}

update_config() {
    local FILE=$1
    local KEY=$2
    local VALUE=$3
    
    if [ -f "$FILE" ]; then
        sed -i "s|^\($KEY\s*=\s*\).*|\1$VALUE|" "$FILE"
    else
        echo -e "${RED}[WARN] No se encontró el archivo de configuración: $FILE${NC}"
    fi
}

compilar_todo() {
    echo -e "${GREEN}=== Compilando Módulos ===${NC}"
    for modulo in kernel_memory kernel_scheduler cpu memory_stick swap io; do
        if [ -d "./$modulo" ]; then
            echo "Compilando $modulo..."
            make clean -C ./$modulo > /dev/null && make -C ./$modulo > /dev/null
        fi
    done
}

wait_for_port() {
    local HOST=$1
    local PORT=$2
    local SERVICE=$3
    echo -e "${YELLOW}Esperando a $SERVICE en $HOST:$PORT...${NC}"
    while ! nc -z "$HOST" "$PORT" 2>/dev/null; do 
        sleep 0.5
    done
    echo -e "${GREEN}$SERVICE está listo y escuchando.${NC}"
}