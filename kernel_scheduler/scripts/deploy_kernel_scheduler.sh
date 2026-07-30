#!/bin/bash
source ./scripts/utils.sh
PRUEBA=$1
SCRIPT_PATH=$2
CONFIG="./kernel_scheduler/KernelScheduler.config"

echo -e "${BLUE}>> Configurando Kernel Scheduler ($PRUEBA)...${NC}"

case $PRUEBA in
    "prueba_base")
        update_config "$CONFIG" "PLANIFICATION_ALGORITHM" "CMN"
        update_config "$CONFIG" "QUEUES_ALGORITHMS" "\[FIFO,RR,FIFO,RR\]"
        update_config "$CONFIG" "RR_QUANTUM" "600"
        update_config "$CONFIG" "QUEUE_PREEMPTION" "TRUE"
        update_config "$CONFIG" "SUSPENSION_TIMEOUT" "60000"
        ;;
esac

echo -e "${GREEN}>> Levantando Kernel Scheduler con script $SCRIPT_PATH...${NC}"
./kernel_scheduler/bin/kernel_scheduler "$CONFIG" "$SCRIPT_PATH" > ./kernel_scheduler/kernel_scheduler.log 2>&1 &