#include "mapping.h"

bool mapping_get_led_range(uint32_t total_cells, uint32_t leds_per_cell,
                           uint32_t width, bool is_snake,
                           uint32_t cell_index,
                           uint32_t *start, uint32_t *end)
{
    if (cell_index >= total_cells) return false;

    uint32_t physical = cell_index;
    if (is_snake && width > 0) {
        uint32_t row = cell_index / width;
        uint32_t col = cell_index % width;
        if (row % 2 != 0) {
            physical = row * width + (width - 1 - col);
        }
    }

    *start = physical * leds_per_cell;
    *end   = *start + leds_per_cell;
    return true;
}
