#include "headers/mmu.h"

bool mmu_traducir_direccion(cpu_state_t* cpu, uint32_t dir_logica, uint32_t tamanio,
                             uint32_t* dir_fisica, t_log* logger) {
    if (cpu->segment_max_size == 0) {
        log_error(logger, "MMU: SEGMENT_MAX_SIZE no inicializado");
        return false;
    }

    uint32_t num_segmento = dir_logica / cpu->segment_max_size;
    uint32_t desplazamiento = dir_logica % cpu->segment_max_size;

    for (uint32_t i = 0; i < cpu->contexto.cant_segmentos; i++) {
        cpu_segmento_t* seg = &cpu->contexto.segmentos[i];
        if (seg->id != num_segmento) continue;

        if (desplazamiento + tamanio > seg->limite) {
            log_error(logger,
                      "PID: %u - Segmentation fault - Segmento %u, desplazamiento %u, tamaño %u, límite %u",
                      cpu->contexto.pid, num_segmento, desplazamiento, tamanio, seg->limite);
            return false;
        }

        *dir_fisica = seg->base + desplazamiento;
        return true;
    }

    log_error(logger, "PID: %u - Segmentation fault - No existe el segmento %u (dir_logica=%u)",
              cpu->contexto.pid, num_segmento, dir_logica);
    return false;
}
