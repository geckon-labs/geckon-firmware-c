#pragma once
#include <stdint.h>
#include <stdbool.h>

bool mapping_get_led_range(uint32_t total_cells, uint32_t leds_per_cell,
                           uint32_t width, bool is_snake,
                           uint32_t cell_index,
                           uint32_t *start, uint32_t *end);
