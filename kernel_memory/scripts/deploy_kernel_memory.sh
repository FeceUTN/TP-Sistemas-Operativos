#!/bin/bash
source ./scripts/utils.sh
PRUEBA=$1
CONFIG="./kernel_memory/KMemory.config"

echo -e "${BLUE}>> Configurando Kernel Memory ($PRUEBA)...${NC}"

case $PRUEBA in
    "prueba_base")
        update_config "$CONFIG" "SEGMENT_MAX_SIZE" "128"
        update_config "$CONFIG" "ALLOCATION_STRATEGY" "BEST"
        update_config "$CONFIG" "INSTRUCTION_DELAY" "250"
        update_config "$CONFIG" "COMPACTION_DELAY" "30000"
        ;;
esac

echo -e "${GREEN}>> Levantando Kernel Memory...${NC}"
./kernel_memory/bin/kernel_memory "$CONFIG" > ./kernel_memory/kernel_memory.log 2>&1 &