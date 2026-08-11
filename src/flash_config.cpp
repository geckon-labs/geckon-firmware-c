#include "flash_config.h"
#include <Arduino.h>
#include <Adafruit_LittleFS.h>
#include <InternalFileSystem.h>

using namespace Adafruit_LittleFS_Namespace;

#define CONFIG_FILE "/geckon.cfg"

void flash_config_init()
{
    InternalFS.begin();
}

bool flash_config_purge_stale()
{
    if (!InternalFS.exists(CONFIG_FILE)) return false;

    uint8_t header[5] = {0};
    bool    valid     = false;

    File f(InternalFS);
    if (f.open(CONFIG_FILE, FILE_O_READ)) {
        valid = (f.read(header, sizeof(header)) == (int)sizeof(header)) &&
                header[0] == GECKON_CFG_MAGIC_0 &&
                header[1] == GECKON_CFG_MAGIC_1 &&
                header[2] == GECKON_CFG_MAGIC_2 &&
                header[3] == GECKON_CFG_MAGIC_3 &&
                header[4] == GECKON_CFG_VERSION;
        f.close();
    }
    /* A file we cannot open is as unusable as one that fails the stamp —
     * either way it must not survive to be half-read by a later boot. */
    if (valid) return false;

    InternalFS.remove(CONFIG_FILE);
    return true;
}
