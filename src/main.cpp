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
/* P0.03 (Arduino pin 3 on nicenano variant) — matches Zephyr/Rust firmware */
#define LED_PIN           PIN_003
#define MAX_LEDS          256
#define MAX_CELLS          64
#define DEFAULT_CELLS      16
#define DEFAULT_LEDS_CELL   4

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
            if (idx < MAX_CELLS) {
                geckon_rgb_t c{static_cast<uint8_t>(msg.set_color.r),
                               static_cast<uint8_t>(msg.set_color.g),
                               static_cast<uint8_t>(msg.set_color.b)};
                anim_init_static(&cellAnims[idx], c);
            }
            break;
        }

        case GECKON_MSG_SET_ANIMATION: {
            uint32_t idx = msg.set_animation.cell_index;
            if (idx < MAX_CELLS) {
                geckon_rgb_t c{static_cast<uint8_t>(msg.set_animation.r),
                               static_cast<uint8_t>(msg.set_animation.g),
                               static_cast<uint8_t>(msg.set_animation.b)};
                anim_init(&cellAnims[idx],
                          anim_effect_from_id(msg.set_animation.effect),
                          c,
                          static_cast<uint8_t>(msg.set_animation.speed));
            }
            break;
        }

        case GECKON_MSG_SET_BRIGHTNESS: {
            uint8_t  b   = static_cast<uint8_t>(
                               msg.set_brightness.brightness > 255
                               ? 255 : msg.set_brightness.brightness);
            uint32_t idx = msg.set_brightness.cell_index;
            if (idx == 0xFFFFu) {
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
            }
            break;
        }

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

    /* LED strip */
    strip.begin();
    strip.clear();
    strip.show();
    strip.setBrightness(255);

    /* Persistent config */
    flash_config_init();
    flash_config_load(&totalCells, &ledsPerCell);

    resetCellAnims();

    /* BLE */
    Bluefruit.begin();
    Bluefruit.setName("Geckon Display");
    Bluefruit.setTxPower(4);
    geckon_ble_begin(onBleWrite);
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
