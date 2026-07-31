#!/bin/bash
# Prueba Estabilidad General (Documento de Pruebas Finales)
#
# A diferencia de las otras pruebas, la cátedra NO fija acá un script .prc ni
# valores de configuración concretos: "Iniciar los módulos indicados por el
# ayudante evaluador con las configuraciones indicadas" / "Esperar las
# indicaciones del ayudante evaluador." Por eso este script es un lanzador
# GENÉRICO y parametrizable, para poder levantar cualquier combinación de
# módulos/configs/CPUs que se pidan en el momento, y quedarse corriendo hasta
# que el ayudante indique qué mirar (no se observan esperas activas ni memory
# leaks).
#
# Uso:
#   bash scripts/prueba_estabilidad_general.sh [NOMBRE_SCRIPT_INICIAL] [CANTIDAD_CPUS]
#
# NOMBRE_SCRIPT_INICIAL es solo el nombre de archivo (ej. "PLANI_PRE_0.prc"),
# relativo a plug-n-pray-pruebas/ (PATH_SCRIPTS) — no una ruta completa, porque
# Kernel Memory ya antepone PATH_SCRIPTS a lo que le llega como path inicial.
#
# Ejemplo:
#   bash scripts/prueba_estabilidad_general.sh PLANI_PRE_0.prc 3
#
# Antes de correrlo, si el ayudante pide valores puntuales de config, editalos
# a mano en kernel_memory/KMemory.config, kernel_scheduler/schedule.config,
# swap/swap.config, o pasale más ENVs/args a este script.
#
# Correr SIEMPRE desde la raíz del repo: bash scripts/prueba_estabilidad_general.sh
source ./scripts/utils.sh

trap cleanup SIGINT EXIT

PORT_KMEMORY=9009
PORT_KSCHEDULER=12507
PRC_BASE="./plug-n-pray-pruebas"
GEN_DIR="./scripts/generated"

SCRIPT_INICIAL="${1:-PLANI_PRE_0.prc}"
CANTIDAD_CPUS="${2:-1}"

# Tamaños de los Memory Stick a levantar (uno por elemento), editable según lo
# que pida el ayudante. Por default levanta uno solo de 256 bytes.
MEMORY_STICKS_SIZES=(${MEMORY_STICKS_SIZES:-256})

KMEMORY_CONFIG="./kernel_memory/KMemory.config"
KSCHEDULER_CONFIG="./kernel_scheduler/schedule.config"
CPU_CONFIG="./cpu/Cpu.config"
IO_CONFIG="./io/io.config"
SWAP_CONFIG="./swap/swap.config"

# memory_stick/bin/memory_stick respeta la firma de la consigna
# (./bin/memory_stick [Archivo Config] [Tamaño]) — todo lo demás (puerto,
# delay, identificador para logs) va adentro del config de cada instancia.
lanzar_memory_stick() {
    local IDENTIFICADOR=$1
    local PUERTO=$2
    local TAMANIO=$3
    local DELAY=$4
    local CONFIG="$GEN_DIR/${IDENTIFICADOR}.config"
    mkdir -p "$GEN_DIR"
    cat > "$CONFIG" <<EOF
LOG_LEVEL=INFO
MEMORY_DELAY=$DELAY
PUERTO_ESCUCHA=$PUERTO
IP_KERNEL_MEMORY=127.0.1.1
PUERTO_KERNEL_MEMORY=$PORT_KMEMORY
IDENTIFICADOR=$IDENTIFICADOR
EOF
    echo -e "${GREEN}>> Levantando Memory Stick $IDENTIFICADOR de tamaño $TAMANIO (puerto $PUERTO)...${NC}"
    ./memory_stick/bin/memory_stick "$CONFIG" "$TAMANIO" > "./memory_stick/memory_stick_${IDENTIFICADOR}.log" 2>&1 &
}

echo -e "${GREEN}=== PREPARANDO ENTORNO PARA PRUEBA ESTABILIDAD GENERAL ===${NC}"
echo -e "${YELLOW}Script inicial: $SCRIPT_INICIAL${NC}"
echo -e "${YELLOW}Cantidad de CPUs: $CANTIDAD_CPUS${NC}"
echo -e "${YELLOW}Memory Sticks: ${MEMORY_STICKS_SIZES[*]}${NC}"
cleanup
compilar_todo

# 1. Kernel Memory (con lo que ya esté en el .config; ajustalo a mano si el
#    ayudante pide otros valores de SEGMENT_MAX_SIZE/ALLOCATION_STRATEGY/etc.)
update_config "$KMEMORY_CONFIG" "PATH_SCRIPTS" "$PRC_BASE"
./kernel_memory/bin/kernel_memory "$KMEMORY_CONFIG" > ./kernel_memory/kernel_memory.log 2>&1 &
wait_for_port "127.0.0.1" "$PORT_KMEMORY" "Kernel Memory"

# 2. SWAP y Memory Sticks
./swap/bin/swap "$SWAP_CONFIG" > ./swap/swap.log 2>&1 &
NUMERO_STICK=1
PUERTO_STICK=9011
for TAMANIO in "${MEMORY_STICKS_SIZES[@]}"; do
    lanzar_memory_stick "stick${NUMERO_STICK}" "$PUERTO_STICK" "$TAMANIO" 1500
    NUMERO_STICK=$((NUMERO_STICK + 1))
    PUERTO_STICK=$((PUERTO_STICK + 1))
done
sleep 1

# 3. Kernel Scheduler
./kernel_scheduler/bin/kernel_scheduler "$KSCHEDULER_CONFIG" "$SCRIPT_INICIAL" > ./kernel_scheduler/kernel_scheduler.log 2>&1 &
wait_for_port "127.0.0.1" "$PORT_KSCHEDULER" "Kernel Scheduler"

# 4. N CPUs
for ((i = 1; i <= CANTIDAD_CPUS; i++)); do
    echo -e "${GREEN}>> Levantando CPU $i...${NC}"
    ./cpu/bin/cpu "$CPU_CONFIG" "$i" > "./cpu/cpu_${i}.log" 2>&1 &
done

# 5. IOs
xterm -T "IO STDIN" -e "./io/bin/io $IO_CONFIG STDIN" &
./io/bin/io "$IO_CONFIG" STDOUT > ./io/io_STDOUT.log 2>&1 &
./io/bin/io "$IO_CONFIG" SLEEP > ./io/io_SLEEP.log 2>&1 &

echo -e "${GREEN}¡Todos los módulos iniciados con éxito!${NC}"
echo -e "\n${BLUE}>>> Entorno arriba y quedará corriendo. Seguí las indicaciones del ayudante"
echo -e ">>> (conectar/desconectar CPUs o Memory Sticks, revisar logs, chequear con"
echo -e ">>> 'ps -T -p <pid>' o 'top -H' que no haya hilos girando en esperas activas, etc.)."
echo -e ">>> Presioná ENTER cuando indiquen terminar, para salir y limpiar... <<<${NC}"
read -p ""

cleanup
