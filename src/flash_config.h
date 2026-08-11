#pragma once
#include <stdint.h>
#include <stdbool.h>

/* ---- Persisted config -------------------------------------------------
 * Firmware <= v2 stored the cell split here and restored it on every boot.
 * That is why a 144-LED unit could come up lit as 64: the app had once sent
 * SetConfig(16, 4), the split was written to LittleFS, and LittleFS survives
 * re-flashing — so the wrong layout outlived the firmware that caused it.
 *
 * The layout is compile-time now (board_config.h) and SetConfig no longer
 * moves it, so any file written by the old scheme is stale by definition.
 * This module exists to retire those files.
 *
 * File format, for whatever writes it next (the planned admin tab):
 *   0..3   magic   'G','E','C','K'
 *   4      cfg version   (GECKON_CFG_VERSION)
 *   5      leds_per_cell
 *   6..7   total_cells   (little endian)
 *   8..9   grid_width    (little endian)
 * A file that does not open with the magic and the current version is not
 * ours to interpret and is removed rather than guessed at.
 */

#define GECKON_CFG_MAGIC_0   'G'
#define GECKON_CFG_MAGIC_1   'E'
#define GECKON_CFG_MAGIC_2   'C'
#define GECKON_CFG_MAGIC_3   'K'

/* Bump when the layout above changes. Independent of FW_VERSION, which
 * versions the BLE wire protocol. */
#define GECKON_CFG_VERSION   1

void flash_config_init();

/* Removes a stored config that lacks the current magic + version stamp.
 * Returns true when one was found and deleted.
 *
 * There is deliberately no save() counterpart: nothing may write the layout
 * while it is compile-time, and adding an unused writer now would only invite
 * the next SetConfig-shaped bug. */
bool flash_config_purge_stale();
