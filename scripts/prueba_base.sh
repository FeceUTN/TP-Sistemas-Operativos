#!/bin/bash
source ./scripts/utils.sh

trap cleanup SIGINT EXIT

# Puertos configurados en tus .config
PORT_KMEMORY=9009
PORT_KSCHEDULER=9001

lanzar_entorno() {
    local SCRIPT_PATH=$1
    echo -e "${YELLOW}--------------------------------------------------${NC}"
    echo -e "${GREEN} Levantando entorno para: ${YELLOW}$SCRIPT_PATH${NC}"
    echo -e "${YELLOW}--------------------------------------------------${NC}"

    # 1. Kernel Memory
    ./scripts/deploy_kernel_memory.sh "prueba_base"
    wait_for_port "127.0.0.1" "$PORT_KMEMORY" "Kernel Memory"

    # 2. SWAP y Memory Stick
    ./scripts/deploy_swap.sh "prueba_base"
    ./scripts/deploy_memory_stick.sh "prueba_base" 256
    sleep 1

    # 3. Kernel Scheduler
    ./scripts/deploy_kernel_scheduler.sh "prueba_base" "$SCRIPT_PATH"
    wait_for_port "127.0.0.1" "$PORT_KSCHEDULER" "Kernel Scheduler"

    # 4. CPU
    ./scripts/deploy_cpu.sh "prueba_base" 1

    # 5. IOs
    ./scripts/deploy_io.sh "prueba_base" STDIN
    ./scripts/deploy_io.sh "prueba_base" STDOUT
    ./scripts/deploy_io.sh "prueba_base" SLEEP
    
    echo -e "${GREEN}¡Todos los módulos iniciados con éxito!${NC}"
}

echo -e "${GREEN}=== PREPARANDO ENTORNO PARA PRUEBA BASE ===${NC}"
cleanup
compilar_todo

# =========================================================
# FASE 1: PLANI_PRE_0.prc (Según especificación de la cátedra)[cite: 5]
# =========================================================
lanzar_entorno "/home/utnso/plug-n-pray-pruebas/PLANI_PRE_0.prc"

echo -e "\n${BLUE}>>> Revisa los logs. Presiona ENTER cuando finalice para la Fase 2... <<<${NC}"
read -p ""

cleanup
sleep 2

# =========================================================
# FASE 2: MEMORIA_PRE_0.prc (Según especificación de la cátedra)[cite: 5]
# =========================================================
lanzar_entorno "/home/utnso/plug-n-pray-pruebas/MEMORIA_PRE_0.prc"

echo -e "\n${BLUE}>>> Prueba Base completada. Presiona ENTER para salir y limpiar... <<<${NC}"
read -p ""
cleanup