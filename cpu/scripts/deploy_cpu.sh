#!/bin/bash
source ./scripts/utils.sh
PRUEBA=$1
ID_CPU=$2
CONFIG="./cpu/CPU_${ID_CPU}.config"

echo -e "${BLUE}>> Configurando CPU $ID_CPU...${NC}"

echo -e "${GREEN}>> Levantando CPU $ID_CPU...${NC}"
./cpu/bin/cpu "$CONFIG" "$ID_CPU" > "./cpu/cpu_${ID_CPU}.log" 2>&1 &