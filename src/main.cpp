#include <Arduino.h>
#include <bluefruit.h>
#include <Adafruit_NeoPixel.h>

#include "geckon_ble.h"
#include "animation.h"
#include "mapping.h"
#include "flash_config.h"
#include "board_config.h"

/* ---- VCC enable -------------------------------------------------------
 * P0.13 gates the 3.3V rail to all external peripherals (LEDs, sensors).
 * MUST be driven HIGH before using the LED strip or any external component.
 * Driving it LOW cuts power to save energy during deep sleep.           */
#define VCC_ENABLE_PIN    PIN_013

/* ---- LED strip -------------------------------------------------------- */
/* Data line: P0.06 — silkscreen "D1" on the ProMicro nRF52840 SuperMini.
 * Verified against the physical board; P0.03 is not broken out at all.    */
#define LED_PIN           PIN_006

/* The layout comes from the board profile selected at build time — see
 * board_config.h and the [env:geckon_*] blocks in platformio.ini. It is not
 * a runtime value: MAX_LEDS sets both the per-frame heap allocation in
 * Adafruit_NeoPixel's nRF52 PWM/DMA path (numBytes*8*2 + 4 bytes, re-malloc'd
 * on every show()) and the wire time (~30us per LED), so it has to equal the
 * real LED count of the enclosure this binary is flashed into.            */
#define MAX_LEDS          GECKON_LED_COUNT
#define MAX_CELLS         GECKON_CELLS

/* Reported to the app in DeviceInfo. Bump on any wire-protocol change.
 * 2 = adds the TX characteristic and all-cells writes.
 * 3 = adds grid_width and board_name to DeviceInfo; the layout is fixed at
 *     build time and SetConfig no longer moves it.
 * 4 = adds SetIdle. Idle standby is off at power-on and configured by the
 *     app; a v3 device idles after 60s whether or not anyone asked.
 * 5 = adds the Comet/Twinkle/Fire/Aurora effects and the phase axis on
 *     SetAnimation, plus the BLE DFU service. A v4 device decodes the phase
 *     field as an unknown tag and skips it, so the effect still plays — in
 *     sync, which is the safe reading of a phase it cannot honour.
 *     v5 is also the first build a user can update over the air; everything
 *     before it needs the USB cable.                                       */
#define FW_VERSION          5

/* Brightness everywhere in this file is RELATIVE to GECKON_MAX_BRIGHTNESS,
 * which the strip applies as a hard ceiling — 255 here is the brightest the
 * enclosure may safely run, not the brightest the LEDs can physically go.
 *
 * Power-on is 80% of that: bright enough to read as a self-test, short of the
 * thermal and current worst case. */
#define BOOT_BRIGHTNESS   204

static Adafruit_NeoPixel strip(MAX_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);

/* ---- Timing ----------------------------------------------------------- */
#define FPS_ACTIVE        30

/* Idle standby is a runtime setting rather than a constant: the board profile
 * supplies only the power-on default — off — and the app pushes the user's
 * choice with SetIdle on every connect. Nothing is persisted, so a unit that is
 * power-cycled away from the app comes back to the default and stays lit. */
static bool     idleEnabled   = (GECKON_IDLE_ENABLED != 0);
static uint32_t idleTimeoutMs = GECKON_IDLE_TIMEOUT_S * 1000UL;
static uint32_t idleFps       = GECKON_IDLE_FPS;

static_assert(GECKON_IDLE_FPS <= FPS_ACTIVE,
              "GECKON_IDLE_FPS must not exceed FPS_ACTIVE — standby is a "
              "slowdown, not a speed-up");

/* ---- Application state ----------------------------------------------- */
static anim_state_t cellAnims[MAX_CELLS];
static uint8_t      savedBrightness[MAX_CELLS];

/* Fixed by the board profile. Const on purpose: a Geckon unit is a sealed
 * lighting box built around a figure, so a layout that can drift at runtime
 * can only ever be wrong. */
static const uint32_t totalCells  = GECKON_CELLS;
static const uint32_t ledsPerCell = GECKON_LEDS_PER_CELL;

static bool     isIdle          = false;
static uint32_t lastActivityMs  = 0;
static uint32_t lastFrameMs     = 0;
static uint32_t framePeriodMs   = 1000u / FPS_ACTIVE;

/* ---- SPSC command queue (BLE task → main task) ----------------------- */
static const uint8_t    CMD_Q = 8;
static geckon_message_t cmdBuf[CMD_Q];
static volatile uint8_t cmdWr = 0;
static volatile uint8_t cmdRd = 0;

static void cmdPush(const geckon_message_t &msg)
{
    uint8_t next = (cmdWr + 1) % CMD_Q;
    if (next == cmdRd) return;   /* full — drop silently */
    cmdBuf[cmdWr] = msg;
    cmdWr = next;
}

static bool cmdPop(geckon_message_t &msg)
{
    if (cmdRd == cmdWr) return false;
    msg = cmdBuf[cmdRd];
    cmdRd = (cmdRd + 1) % CMD_Q;
    return true;
}

/* Invoked from BLE task — guard queue with critical section */
static void onBleWrite(const geckon_message_t *msg)
{
    taskENTER_CRITICAL();
    cmdPush(*msg);
    taskEXIT_CRITICAL();
}

/* ---- Helpers ---------------------------------------------------------- */
/* Cells per row, from the board profile. This used to be guessed from the
 * cell count, which meant the real geometry existed nowhere the app could
 * read it — so the app guessed too, and a 36-cell unit came up as a 16-cell
 * one. It is published in DeviceInfo now. */
static uint32_t gridWidth()
{
    return GECKON_GRID_WIDTH;
}

/* Tells every cell where it sits on the strip, 0..1.
 *
 * Measured in physical LED position rather than cell index so the phase modes
 * read smoothly under snake wiring — cell 4 of a 4-wide grid is the start of
 * row 1, which is physically adjacent to cell 3, not a third of the way back.
 * Runs once; anim_init() preserves what it sets. */
static void initCellGeometry()
{
    uint32_t w = gridWidth();
    for (uint32_t c = 0; c < totalCells && c < MAX_CELLS; c++) {
        uint32_t start, end;
        if (!mapping_get_led_range(totalCells, ledsPerCell, w, true, c, &start, &end))
            continue;
        anim_set_position(&cellAnims[c],
                          static_cast<float>(start) / static_cast<float>(MAX_LEDS));
    }
}

static void resetCellAnims()
{
    geckon_rgb_t black{0, 0, 0};
    for (int i = 0; i < MAX_CELLS; i++) {
        anim_init_static(&cellAnims[i], black);
        savedBrightness[i] = 255;
    }
}

/* Standby: dim the whole strip and render lazily. savedBrightness[] is what
 * makes this reversible — each cell's own level is stashed on the way in, so
 * waking restores what the user set rather than a single global value. */
static void enterIdle()
{
    isIdle        = true;
    framePeriodMs = 1000u / idleFps;
    for (int i = 0; i < MAX_CELLS; i++) {
        savedBrightness[i]      = cellAnims[i].brightness;
        cellAnims[i].brightness = GECKON_IDLE_BRIGHTNESS;
    }
}

static void exitIdle()
{
    isIdle        = false;
    framePeriodMs = 1000u / FPS_ACTIVE;
    for (int i = 0; i < MAX_CELLS; i++) {
        cellAnims[i].brightness = savedBrightness[i];
    }
}

/* Publishes the current layout on the TX characteristic. Call whenever the
 * config changes so a connected app never acts on a stale split. */
static void publishDeviceInfo()
{
    geckon_device_info_t info;
    info.device_id = (static_cast<uint64_t>(NRF_FICR->DEVICEID[1]) << 32) |
                      static_cast<uint64_t>(NRF_FICR->DEVICEID[0]);
    info.firmware_version = FW_VERSION;
    info.total_cells      = totalCells;
    info.leds_per_cell    = ledsPerCell;
    info.led_count        = MAX_LEDS;
    info.grid_width       = gridWidth();
    info.board_name       = GECKON_BOARD_NAME;

    uint8_t buf[GECKON_DEVICE_INFO_MAX_LEN];
    size_t  n = geckon_proto_encode_device_info(&info, buf, sizeof(buf));
    if (n > 0) geckon_ble_publish(buf, static_cast<uint16_t>(n));
}

/* nRF52840 GPIOs come up in standard drive (~0.5mA). WS2812B wants sharp
 * edges at 800kHz, so put the data pin in high drive (H0H1, ~5mA). This
 * survives the PWM peripheral taking the pin over — PSEL only routes the
 * peripheral, PIN_CNF still controls the pad.                             */
static void ledPinHighDrive()
{
    uint32_t       gpio = g_ADigitalPinMap[LED_PIN];
    NRF_GPIO_Type *port = (gpio < 32) ? NRF_P0 : NRF_P1;
    uint32_t       idx  = gpio & 0x1F;

    uint32_t cnf = port->PIN_CNF[idx];
    cnf &= ~GPIO_PIN_CNF_DRIVE_Msk;
    cnf |=  (GPIO_PIN_CNF_DRIVE_H0H1 << GPIO_PIN_CNF_DRIVE_Pos);
    port->PIN_CNF[idx] = cnf;
}

/* Power-on state: a rainbow wave travelling the length of the strip.
 * Doubles as a wiring self-test — a healthy strip lights every LED and the
 * hue moves smoothly, so dark or randomly-coloured runs point at the data
 * line or the supply rather than at the firmware.                         */
static void startBootWave()
{
    geckon_rgb_t white{255, 255, 255};

    for (uint32_t c = 0; c < totalCells && c < MAX_CELLS; c++) {
        /* Phase by physical LED position, which is what initCellGeometry()
         * already measured — this used to poke progress per cell by hand. */
        anim_init(&cellAnims[c], ANIM_RAINBOW, white, 1, ANIM_PHASE_WAVE);
        cellAnims[c].brightness = BOOT_BRIGHTNESS;
        savedBrightness[c]      = BOOT_BRIGHTNESS;
    }
}

/* ---- Frame render ----------------------------------------------------- */
static void renderFrame(float dt)
{
    uint32_t w = gridWidth();
    for (uint32_t c = 0; c < totalCells && c < MAX_CELLS; c++) {
        geckon_rgb_t color = anim_tick(&cellAnims[c], dt);
        uint32_t     start, end;
        if (!mapping_get_led_range(totalCells, ledsPerCell, w, true, c, &start, &end))
            continue;
        for (uint32_t i = start; i < end && i < MAX_LEDS; i++) {
            strip.setPixelColor(i, strip.Color(color.r, color.g, color.b));
        }
    }
    strip.show();
}

/* ---- Command processing ---------------------------------------------- */
static bool processCommands()
{
    geckon_message_t msg;
    bool gotCmd = false;

    for (;;) {
        taskENTER_CRITICAL();
        bool got = cmdPop(msg);
        taskEXIT_CRITICAL();
        if (!got) break;

        gotCmd = true;
        switch (msg.type) {

        case GECKON_MSG_SET_COLOR: {
            uint32_t idx = msg.set_color.cell_index;
            geckon_rgb_t c{static_cast<uint8_t>(msg.set_color.r),
                           static_cast<uint8_t>(msg.set_color.g),
                           static_cast<uint8_t>(msg.set_color.b)};
            if (idx == GECKON_CELL_ALL) {
                for (int i = 0; i < MAX_CELLS; i++) {
                    anim_init_static(&cellAnims[i], c);
                    cellAnims[i].brightness = savedBrightness[i];
                }
            } else if (idx < MAX_CELLS) {
                anim_init_static(&cellAnims[idx], c);
                cellAnims[idx].brightness = savedBrightness[idx];
            }
            break;
        }

        case GECKON_MSG_SET_ANIMATION: {
            uint32_t      idx = msg.set_animation.cell_index;
            anim_effect_t fx  = anim_effect_from_id(msg.set_animation.effect);
            anim_phase_t  ph  = anim_phase_from_id(msg.set_animation.phase);
            uint8_t       spd = static_cast<uint8_t>(msg.set_animation.speed);
            geckon_rgb_t  c{static_cast<uint8_t>(msg.set_animation.r),
                            static_cast<uint8_t>(msg.set_animation.g),
                            static_cast<uint8_t>(msg.set_animation.b)};
            /* anim_init() resets brightness to 255, which would flash the
             * strip to full on every colour change. Restore what the user
             * last set so brightness survives independently of colour. */
            if (idx == GECKON_CELL_ALL) {
                for (int i = 0; i < MAX_CELLS; i++) {
                    anim_init(&cellAnims[i], fx, c, spd, ph);
                    cellAnims[i].brightness = savedBrightness[i];
                }
            } else if (idx < MAX_CELLS) {
                anim_init(&cellAnims[idx], fx, c, spd, ph);
                cellAnims[idx].brightness = savedBrightness[idx];
            }
            break;
        }

        case GECKON_MSG_SET_BRIGHTNESS: {
            uint8_t  b   = static_cast<uint8_t>(
                               msg.set_brightness.brightness > 255
                               ? 255 : msg.set_brightness.brightness);
            uint32_t idx = msg.set_brightness.cell_index;
            if (idx == GECKON_CELL_ALL) {
                for (int i = 0; i < MAX_CELLS; i++) {
                    cellAnims[i].brightness = b;
                    savedBrightness[i]      = b;
                }
            } else if (idx < MAX_CELLS) {
                cellAnims[idx].brightness = b;
                savedBrightness[idx]      = b;
            }
            break;
        }

        case GECKON_MSG_SET_CONFIG:
            /* Ignored by design. The layout is a property of the enclosure,
             * fixed at build time by the board profile, and this message is
             * how it used to go wrong: an app that sent SetConfig(16, 4) to a
             * 144-LED unit left 80 LEDs dark, and the split was persisted, so
             * the fault outlived both the write and the firmware.
             *
             * Re-publish instead, so a caller that still sends this learns the
             * real layout rather than assuming its request took effect. An
             * admin path may reinstate the write later; it will need the flash
             * format in flash_config.h and a way to prove the enclosure
             * actually changed. */
            publishDeviceInfo();
            break;

        case GECKON_MSG_SET_IDLE: {
            /* Standby is the app's call and is re-pushed on every connect, so
             * this is the only place it is ever set — nothing here writes to
             * flash. Values are clamped rather than rejected: a caller that
             * asks for 0 fps still leaves a device that renders.
             *
             * Turning standby off while the strip is dimmed needs no special
             * case — this is a command, so the activity check in loop() has
             * already woken it by the time the new setting is read. */
            idleEnabled = msg.set_idle.enabled != 0;

            uint32_t t = msg.set_idle.timeout_s;
            if (t < GECKON_IDLE_TIMEOUT_MIN_S) t = GECKON_IDLE_TIMEOUT_MIN_S;
            if (t > GECKON_IDLE_TIMEOUT_MAX_S) t = GECKON_IDLE_TIMEOUT_MAX_S;
            idleTimeoutMs = t * 1000UL;

            uint32_t f = msg.set_idle.fps;
            if (f < GECKON_IDLE_FPS_MIN) f = GECKON_IDLE_FPS_MIN;
            if (f > FPS_ACTIVE)          f = FPS_ACTIVE;
            idleFps = f;
            break;
        }

        case GECKON_MSG_GET_DEVICE_INFO:
            publishDeviceInfo();
            break;

        default: break;
        }
    }
    return gotCmd;
}

/* ---- Arduino entry points -------------------------------------------- */
void setup()
{
    /* Enable VCC rail — P0.13 gates power to all external peripherals.
     * Without this the LED strip receives no power regardless of data. */
    pinMode(VCC_ENABLE_PIN, OUTPUT);
    digitalWrite(VCC_ENABLE_PIN, HIGH);
    delay(1); /* let rail stabilise before driving data */

    /* LED strip. Deliberately no clear()/show() here — the strip must light
     * on power-up, not blink dark first.                                   */
    strip.begin();
    ledPinHighDrive();
    /* The thermal ceiling, enforced once at the strip. Every per-cell value is
     * scaled into this on show(), so nothing downstream — boot wave, idle
     * dimming, a future effect, a malformed SetBrightness — can drive the box
     * hotter than the profile allows. */
    strip.setBrightness(GECKON_MAX_BRIGHTNESS);

    /* Retire any layout persisted by firmware <= v2. The layout is compile
     * time now, so a leftover file cannot change this boot — clearing it
     * stops a future reader from trusting a split that no longer matches the
     * board. This is what un-sticks a unit that the old app pinned to 64. */
    flash_config_init();
    flash_config_purge_stale();

    initCellGeometry();
    resetCellAnims();
    startBootWave();

    /* Push the first frame before BLE bring-up — Bluefruit.begin() takes
     * long enough that rendering after it would show as a dark gap.       */
    renderFrame(0.0f);

    /* BLE */
    geckon_ble_preconfig();          /* must precede begin() — sizes SD RAM */
    Bluefruit.begin();
    Bluefruit.setName("Geckon Display");
    Bluefruit.setTxPower(4);
    geckon_ble_begin(onBleWrite);
    /* Seed the TX characteristic before advertising so the very first read
     * after a connect already returns the real layout. */
    publishDeviceInfo();
    geckon_ble_start_adv();

    lastActivityMs = millis();
    lastFrameMs    = millis();
}

void loop()
{
    uint32_t now = millis();

    if (now - lastFrameMs < framePeriodMs) {
        yield();   /* let BLE stack run between frames */
        return;
    }
    lastFrameMs = now;

    bool gotCmd = processCommands();

    /* Activity / idle management. Waking is unconditional — a unit left dim by
     * a setting the user has since turned off must still come back on the next
     * command, so only the descent into standby is gated. */
    if (gotCmd) {
        lastActivityMs = now;
        if (isIdle) exitIdle();
    } else if (idleEnabled && !isIdle &&
               (now - lastActivityMs) >= idleTimeoutMs) {
        enterIdle();
    }

    float dt = isIdle ? (1.0f / static_cast<float>(idleFps))
                      : (1.0f / FPS_ACTIVE);
    renderFrame(dt);
}
