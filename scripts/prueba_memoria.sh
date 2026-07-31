#!/bin/bash
# Prueba Memoria (Documento de Pruebas Finales)
#
# NOTA: ver aclaración de rutas reales en prueba_planificacion_corto_plazo.sh
# (no usa deploy_*.sh, apunta directo a los configs reales del repo).
#
# Correr SIEMPRE desde la raíz del repo: bash scripts/prueba_memoria.sh
source ./scripts/utils.sh

trap cleanup SIGINT EXIT

PORT_KMEMORY=9009
PORT_KSCHEDULER=12507
PRC_BASE="./plug-n-pray-pruebas"
GEN_DIR="./scripts/generated"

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

lanzar_entorno() {
    local ALLOCATION_STRATEGY=$1
    echo -e "${YELLOW}--------------------------------------------------${NC}"
    echo -e "${GREEN} Levantando entorno con ALLOCATION_STRATEGY=${YELLOW}$ALLOCATION_STRATEGY${NC}"
    echo -e "${YELLOW}--------------------------------------------------${NC}"

    # 1. Kernel Memory
    update_config "$KMEMORY_CONFIG" "PATH_SCRIPTS" "$PRC_BASE"
    update_config "$KMEMORY_CONFIG" "SEGMENT_MAX_SIZE" "128"
    update_config "$KMEMORY_CONFIG" "ALLOCATION_STRATEGY" "$ALLOCATION_STRATEGY"
    update_config "$KMEMORY_CONFIG" "INSTRUCTION_DELAY" "500"
    update_config "$KMEMORY_CONFIG" "COMPACTION_DELAY" "30000"
    ./kernel_memory/bin/kernel_memory "$KMEMORY_CONFIG" > ./kernel_memory/kernel_memory.log 2>&1 &
    wait_for_port "127.0.0.1" "$PORT_KMEMORY" "Kernel Memory"

    # 2. SWAP y 4 Memory Sticks: 16, 32, 64 y 128 bytes
    ./swap/bin/swap "$SWAP_CONFIG" > ./swap/swap.log 2>&1 &
    lanzar_memory_stick stick1 9011 16 1500
    lanzar_memory_stick stick2 9012 32 1500
    lanzar_memory_stick stick3 9013 64 1500
    lanzar_memory_stick stick4 9014 128 1500
    sleep 1

    # 3. Kernel Scheduler
    update_config "$KSCHEDULER_CONFIG" "PLANIFICATION_ALGORITHM" "RR"
    update_config "$KSCHEDULER_CONFIG" "RR_QUANTUM" "1500"
    update_config "$KSCHEDULER_CONFIG" "QUEUE_PREEMPTION" "TRUE"
    update_config "$KSCHEDULER_CONFIG" "SUSPENSION_TIMEOUT" "35000"
    ./kernel_scheduler/bin/kernel_scheduler "$KSCHEDULER_CONFIG" "PLANI_MEM.prc" > ./kernel_scheduler/kernel_scheduler.log 2>&1 &
    wait_for_port "127.0.0.1" "$PORT_KSCHEDULER" "Kernel Scheduler"

    # 4. CPU
    ./cpu/bin/cpu "$CPU_CONFIG" 1 > ./cpu/cpu_1.log 2>&1 &

    # 5. IOs
    xterm -T "IO STDIN" -e "./io/bin/io $IO_CONFIG STDIN" &
    ./io/bin/io "$IO_CONFIG" STDOUT > ./io/io_STDOUT.log 2>&1 &
    ./io/bin/io "$IO_CONFIG" SLEEP > ./io/io_SLEEP.log 2>&1 &

    echo -e "${GREEN}¡Todos los módulos iniciados con éxito!${NC}"
}

echo -e "${GREEN}=== PREPARANDO ENTORNO PARA PRUEBA MEMORIA ===${NC}"
cleanup
compilar_todo

# =========================================================
# FASE 1: ALLOCATION_STRATEGY=BEST
# =========================================================
lanzar_entorno "BEST"

echo -e "\n${BLUE}>>> Revisa los logs (compactación y valores leídos/escritos)."
echo -e ">>> Presiona ENTER cuando finalice para pasar a la Fase 2 (WORST)... <<<${NC}"
read -p ""

cleanup
sleep 2

# =========================================================
# FASE 2: ALLOCATION_STRATEGY=WORST
# =========================================================
lanzar_entorno "WORST"

echo -e "\n${BLUE}>>> Prueba Memoria completada. Presiona ENTER para salir y limpiar... <<<${NC}"
read -p ""

cleanup
