#!/bin/bash
source ./scripts/utils.sh
PRUEBA=$1
TIPO_IO=$2
CONFIG="./io/IO_${TIPO_IO}.config"

echo -e "${BLUE}>> Configurando IO ($TIPO_IO)...${NC}"

echo -e "${GREEN}>> Levantando IO Tipo: $TIPO_IO...${NC}"
if [ "$TIPO_IO" == "STDIN" ]; then
    xterm -T "IO STDIN" -e "./io/bin/io $CONFIG $TIPO_IO" &
else
    ./io/bin/io "$CONFIG" "$TIPO_IO" > "./io/io_${TIPO_IO}.log" 2>&1 &
fi