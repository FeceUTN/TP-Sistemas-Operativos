#!/bin/bash
source ./scripts/utils.sh
PRUEBA=$1
CONFIG="./swap/SWAP.config"

echo -e "${BLUE}>> Configurando SWAP ($PRUEBA)...${NC}"

case $PRUEBA in
    "prueba_base")
        update_config "$CONFIG" "SWAP_FILE_SIZE" "2048"
        update_config "$CONFIG" "BLOCK_SIZE" "64"
        ;;
esac

echo -e "${GREEN}>> Levantando SWAP...${NC}"
./swap/bin/swap "$CONFIG" > ./swap/swap.log 2>&1 &