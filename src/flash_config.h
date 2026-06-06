#pragma once
#include <stdint.h>

void flash_config_init();
void flash_config_load(uint32_t *total_cells, uint32_t *leds_per_cell);

/* Throttled: writes at most once per FLASH_COOLDOWN_MS regardless of call frequency */
void flash_config_save(uint32_t total_cells, uint32_t leds_per_cell);
