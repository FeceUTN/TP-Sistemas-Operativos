#!/bin/bash
source ./scripts/utils.sh
PRUEBA=$1
TAMANO=$2
CONFIG="./memory_stick/MemoryStick_${TAMANO}.config"

echo -e "${BLUE}>> Configurando Memory Stick ($TAMANO)...${NC}"

case $PRUEBA in
    "prueba_base")
        update_config "$CONFIG" "MEMORY_DELAY" "1500"
        ;;
esac

echo -e "${GREEN}>> Levantando Memory Stick de tamaño $TAMANO...${NC}"
./memory_stick/bin/memory_stick "$CONFIG" "$TAMANO" > "./memory_stick/memory_stick_${TAMANO}.log" 2>&1 &