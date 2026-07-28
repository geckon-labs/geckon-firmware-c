#include <Arduino.h>
#include <bluefruit.h>
#include <Adafruit_NeoPixel.h>

#include "geckon_ble.h"
#include "animation.h"
#include "mapping.h"
#include "flash_config.h"

/* ---- VCC enable -------------------------------------------------------
 * P0.13 gates the 3.3V rail to all external peripherals (LEDs, sensors).
 * MUST be driven HIGH before using the LED strip or any external component.
 * Driving it LOW cuts power to save energy during deep sleep.           */
#define VCC_ENABLE_PIN    PIN_013

/* ---- LED strip -------------------------------------------------------- */
/* Data line: P0.06 — silkscreen "D1" on the ProMicro nRF52840 SuperMini.
 * Verified against the physical board; P0.03 is not broken out at all.    */
#define LED_PIN           PIN_006

/* MAX_LEDS is the physical strip length, not a generous ceiling: it sets
 * both the per-frame heap allocation in Adafruit_NeoPixel's nRF52 PWM/DMA
 * path (numBytes*8*2 + 4 bytes, re-malloc'd on every show()) and the wire
 * time (~30us per LED). Oversizing it makes that allocation more likely to
 * fail, which silently drops show() into an interrupt-sensitive bit-bang
 * fallback and garbles the strip. Keep it equal to the real LED count.    */
#define MAX_LEDS          144
#define MAX_CELLS          64
#define DEFAULT_CELLS      36   /* 36 cells x 4 LEDs = 144 = whole strip   */
#define DEFAULT_LEDS_CELL   4

/* Reported to the app in DeviceInfo. Bump on any wire-protocol change.
 * 2 = adds the TX characteristic and all-cells writes.                    */
#define FW_VERSION          2

/* Power-on brightness. 144 LEDs at full white is ~8.6A; a bench 5V supply
 * that sags will brown the strip out and look like a signal fault.        */
#define BOOT_BRIGHTNESS    64

static Adafruit_NeoPixel strip(MAX_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);

/* ---- Timing ----------------------------------------------------------- */
#define FPS_ACTIVE        30
#define FPS_IDLE           5
#define IDLE_TIMEOUT_MS   60000UL
#define IDLE_BRIGHTNESS    25

/* ---- Application state ----------------------------------------------- */
static anim_state_t cellAnims[MAX_CELLS];
static uint8_t      savedBrightness[MAX_CELLS];

static uint32_t totalCells  = DEFAULT_CELLS;
static uint32_t ledsPerCell = DEFAULT_LEDS_CELL;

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
static uint32_t gridWidth()
{
    if (totalCells >= 40) return 8;
    if (totalCells >= 16) return 4;
    return 3;
}

static void resetCellAnims()
{
    geckon_rgb_t black{0, 0, 0};
    for (int i = 0; i < MAX_CELLS; i++) {
        anim_init_static(&cellAnims[i], black);
        savedBrightness[i] = 255;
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
    uint32_t     w     = gridWidth();
    geckon_rgb_t white{255, 255, 255};

    for (uint32_t c = 0; c < totalCells && c < MAX_CELLS; c++) {
        uint32_t start, end;
        if (!mapping_get_led_range(totalCells, ledsPerCell, w, true, c, &start, &end))
            continue;

        anim_init(&cellAnims[c], ANIM_RAINBOW, white, 1);
        /* Phase by physical LED position, not cell index, so the wave reads
         * smoothly along the strip even under snake ordering. */
        cellAnims[c].progress   = static_cast<float>(start) / static_cast<float>(MAX_LEDS);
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
            uint8_t       spd = static_cast<uint8_t>(msg.set_animation.speed);
            geckon_rgb_t  c{static_cast<uint8_t>(msg.set_animation.r),
                            static_cast<uint8_t>(msg.set_animation.g),
                            static_cast<uint8_t>(msg.set_animation.b)};
            /* anim_init() resets brightness to 255, which would flash the
             * strip to full on every colour change. Restore what the user
             * last set so brightness survives independently of colour. */
            if (idx == GECKON_CELL_ALL) {
                for (int i = 0; i < MAX_CELLS; i++) {
                    anim_init(&cellAnims[i], fx, c, spd);
                    cellAnims[i].brightness = savedBrightness[i];
                }
            } else if (idx < MAX_CELLS) {
                anim_init(&cellAnims[idx], fx, c, spd);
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

        case GECKON_MSG_SET_CONFIG: {
            uint32_t tc = msg.set_config.total_cells;
            uint32_t lc = msg.set_config.leds_per_cell;
            if (tc > 0 && tc <= MAX_CELLS && lc > 0 && lc <= 10) {
                totalCells  = tc;
                ledsPerCell = lc;
                resetCellAnims();
                flash_config_save(totalCells, ledsPerCell);
                publishDeviceInfo();   /* layout changed — tell the app */
            }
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
     * on power-up, not blink dark first. Cell config has to be loaded before
     * the first frame so the wave spans the whole strip.                   */
    strip.begin();
    ledPinHighDrive();
    strip.setBrightness(255);

    /* Persistent config */
    flash_config_init();
    flash_config_load(&totalCells, &ledsPerCell);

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

    /* Activity / idle management */
    if (gotCmd) {
        lastActivityMs = now;
        if (isIdle) {
            isIdle        = false;
            framePeriodMs = 1000u / FPS_ACTIVE;
            for (int i = 0; i < MAX_CELLS; i++) {
                cellAnims[i].brightness = savedBrightness[i];
            }
        }
    } else if (!isIdle && (now - lastActivityMs) >= IDLE_TIMEOUT_MS) {
        isIdle        = true;
        framePeriodMs = 1000u / FPS_IDLE;
        for (int i = 0; i < MAX_CELLS; i++) {
            savedBrightness[i]      = cellAnims[i].brightness;
            cellAnims[i].brightness = IDLE_BRIGHTNESS;
        }
    }

    float dt = isIdle ? (1.0f / FPS_IDLE) : (1.0f / FPS_ACTIVE);
    renderFrame(dt);
}
