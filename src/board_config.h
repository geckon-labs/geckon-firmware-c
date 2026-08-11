#pragma once
#include <stdint.h>

/* ---- Board profile ----------------------------------------------------
 * The single source of truth for the physical LED layout.
 *
 * A Geckon unit is a sealed lighting box built around one figure, so the
 * layout is a property of the enclosure, not something the user can change:
 * getting it wrong leaves LEDs dark or lights them in the wrong order. Every
 * value here is therefore fixed at build time and published read-only in
 * DeviceInfo — SetConfig deliberately cannot move them (see main.cpp).
 *
 * Select a board with `pio run -e geckon_pro`; profiles live in
 * platformio.ini. To add one, copy an [env:geckon_*] block and set the five
 * -D flags. The static_asserts below reject a layout that does not physically
 * add up, so a bad profile fails the build instead of shipping dark LEDs.
 *
 * GECKON_GRID_WIDTH is measured in CELLS per row, not LEDs — it is what the
 * snake mapping in mapping.cpp divides by, and what the app uses to draw the
 * grid. Rows are derived: cells / width.
 */

#ifndef GECKON_BOARD_NAME
#define GECKON_BOARD_NAME   "Geckon Pro"
#endif

/* Physical strip length. Sizes the NeoPixel PWM/DMA allocation, so it must
 * equal the real LED count — oversizing makes that allocation more likely to
 * fail, which silently drops show() into a bit-bang fallback and garbles the
 * strip. */
#ifndef GECKON_LED_COUNT
#define GECKON_LED_COUNT    144
#endif

#ifndef GECKON_LEDS_PER_CELL
#define GECKON_LEDS_PER_CELL  4
#endif

#ifndef GECKON_CELLS
#define GECKON_CELLS        (GECKON_LED_COUNT / GECKON_LEDS_PER_CELL)
#endif

/* Cells per row. 1 renders the unit as a single line. */
#ifndef GECKON_GRID_WIDTH
#define GECKON_GRID_WIDTH     4
#endif

#define GECKON_GRID_ROWS    (GECKON_CELLS / GECKON_GRID_WIDTH)

/* Hard output ceiling, applied at the strip rather than per cell, so no code
 * path can exceed it — not the boot wave, not a stray SetBrightness, not a
 * future effect.
 *
 * A sealed box has nowhere to dump heat, and 144 LEDs at full white is ~8.6A
 * on a 5V rail that a bench supply will sag under long before the strip is
 * happy. 80/255 caps that near 2.7A worst case.
 *
 * Everything upstream stays 0..255 and becomes RELATIVE: 255 now means "as
 * bright as this enclosure may safely go", which is what the percentage in the
 * app already reads as. Raise it only with a thermal measurement in hand. */
#ifndef GECKON_MAX_BRIGHTNESS
#define GECKON_MAX_BRIGHTNESS  80
#endif

/* ---- Idle standby ------------------------------------------------------
 * After a stretch with no command the unit can drop to a dim, low-framerate
 * standby — easier on the supply, and kinder to a sealed box that has been
 * lit for hours.
 *
 * OFF by default, and deliberately not persisted anywhere. A Geckon is a
 * display piece: a box that dims itself on a shelf while nobody is holding a
 * phone is a fault to whoever is looking at it, so the behaviour only exists
 * once an app has asked for it. The app owns the preference and pushes SetIdle
 * on every connect; a power cycle returns to the default below until it does.
 *
 * These are the power-on values, not a lock — SetIdle may set any timeout and
 * framerate inside the guardrails further down.
 */
#ifndef GECKON_IDLE_ENABLED
#define GECKON_IDLE_ENABLED       0
#endif

#ifndef GECKON_IDLE_TIMEOUT_S
#define GECKON_IDLE_TIMEOUT_S    60
#endif

#ifndef GECKON_IDLE_FPS
#define GECKON_IDLE_FPS           5
#endif

/* Standby output, RELATIVE to GECKON_MAX_BRIGHTNESS like every other
 * brightness in this firmware — ~31% of what the enclosure may safely run. */
#ifndef GECKON_IDLE_BRIGHTNESS
#define GECKON_IDLE_BRIGHTNESS   80
#endif

/* What SetIdle is allowed to ask for. A 0s timeout would idle the strip
 * between two consecutive writes, and 0 fps would divide by zero in the frame
 * pacing. Both are clamped rather than rejected, so a caller that gets it
 * wrong still leaves a working device. The upper fps bound is FPS_ACTIVE,
 * which lives in main.cpp — idle is a slowdown, never a speed-up. */
#define GECKON_IDLE_TIMEOUT_MIN_S    5u
#define GECKON_IDLE_TIMEOUT_MAX_S 3600u
#define GECKON_IDLE_FPS_MIN          1u

/* A layout that does not divide evenly would leave LEDs unaddressed at one
 * end of the strip, or map two cells onto the same run. Both are silent at
 * runtime and obvious here. */
static_assert(GECKON_LED_COUNT > 0 && GECKON_LED_COUNT <= 300,
              "GECKON_LED_COUNT out of range for a single WS2812B run");
static_assert(GECKON_LEDS_PER_CELL > 0 && GECKON_LEDS_PER_CELL <= 10,
              "GECKON_LEDS_PER_CELL must be 1..10");
static_assert(GECKON_CELLS * GECKON_LEDS_PER_CELL == GECKON_LED_COUNT,
              "cells x leds_per_cell must equal led_count — "
              "the split does not span the strip");
static_assert(GECKON_GRID_WIDTH > 0 && GECKON_GRID_WIDTH <= GECKON_CELLS,
              "GECKON_GRID_WIDTH must be 1..cells");
static_assert(GECKON_CELLS % GECKON_GRID_WIDTH == 0,
              "cells must divide evenly into rows — "
              "pick a width that fits, or change leds_per_cell");
static_assert(GECKON_MAX_BRIGHTNESS > 0 && GECKON_MAX_BRIGHTNESS <= 255,
              "GECKON_MAX_BRIGHTNESS must be 1..255");
static_assert(GECKON_IDLE_TIMEOUT_S >= GECKON_IDLE_TIMEOUT_MIN_S &&
              GECKON_IDLE_TIMEOUT_S <= GECKON_IDLE_TIMEOUT_MAX_S,
              "GECKON_IDLE_TIMEOUT_S must be 5..3600 seconds");
static_assert(GECKON_IDLE_FPS >= GECKON_IDLE_FPS_MIN,
              "GECKON_IDLE_FPS must be at least 1 — 0 divides by zero in the "
              "frame pacing");
static_assert(GECKON_IDLE_BRIGHTNESS > 0 && GECKON_IDLE_BRIGHTNESS <= 255,
              "GECKON_IDLE_BRIGHTNESS must be 1..255");
