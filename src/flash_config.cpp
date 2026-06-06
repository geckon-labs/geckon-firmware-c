#include "flash_config.h"
#include <Arduino.h>
#include <Adafruit_LittleFS.h>
#include <InternalFileSystem.h>

using namespace Adafruit_LittleFS_Namespace;

#define CONFIG_FILE       "/geckon.cfg"
#define FLASH_COOLDOWN_MS 10000UL

static uint32_t s_lastSaveMs = 0;

void flash_config_init()
{
    InternalFS.begin();
}

void flash_config_load(uint32_t *total_cells, uint32_t *leds_per_cell)
{
    if (!InternalFS.exists(CONFIG_FILE)) return;

    File f(InternalFS);
    if (!f.open(CONFIG_FILE, FILE_O_READ)) return;

    uint32_t tc = 0, lc = 0;
    bool ok = (f.read(&tc, sizeof(tc)) == (int)sizeof(tc)) &&
              (f.read(&lc, sizeof(lc)) == (int)sizeof(lc));
    f.close();

    if (ok && tc > 0 && tc <= 64 && lc > 0 && lc <= 10) {
        *total_cells   = tc;
        *leds_per_cell = lc;
    }
}

void flash_config_save(uint32_t total_cells, uint32_t leds_per_cell)
{
    uint32_t now = millis();
    if (now - s_lastSaveMs < FLASH_COOLDOWN_MS) return;
    s_lastSaveMs = now;

    InternalFS.remove(CONFIG_FILE);     /* LittleFS: remove then re-create */

    File f(InternalFS);
    if (!f.open(CONFIG_FILE, FILE_O_WRITE)) return;

    f.write(reinterpret_cast<const uint8_t *>(&total_cells),   sizeof(total_cells));
    f.write(reinterpret_cast<const uint8_t *>(&leds_per_cell), sizeof(leds_per_cell));
    f.close();
}
