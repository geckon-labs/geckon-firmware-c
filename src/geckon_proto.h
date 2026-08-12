#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* cell_index sentinel meaning "every cell".
 * Honoured by SetColor, SetAnimation and SetBrightness, so the app can drive
 * the whole strip with one write instead of one write per cell. */
#define GECKON_CELL_ALL 0xFFFFu

typedef enum {
    GECKON_MSG_NONE = 0,
    GECKON_MSG_SET_COLOR,
    GECKON_MSG_SET_CONFIG,
    GECKON_MSG_SET_ANIMATION,
    GECKON_MSG_SET_BRIGHTNESS,
    GECKON_MSG_GET_DEVICE_INFO,
    GECKON_MSG_SET_IDLE,
} geckon_msg_type_t;

typedef struct {
    uint32_t cell_index;
    uint32_t r, g, b;
} geckon_set_color_t;

typedef struct {
    uint32_t total_cells;
    uint32_t leds_per_cell;
} geckon_set_config_t;

typedef struct {
    uint32_t cell_index;
    uint32_t effect;
    uint32_t r, g, b;
    uint32_t speed;
    uint32_t phase;   /* anim_phase_t — how cell position offsets the cycle */
} geckon_set_animation_t;

typedef struct {
    uint32_t cell_index;
    uint32_t brightness;
} geckon_set_brightness_t;

/* Idle standby, pushed by the app on every connect. The device stores none of
 * it — see the idle block in board_config.h for why. */
typedef struct {
    uint32_t enabled;    /* 0 = never idle */
    uint32_t timeout_s;  /* seconds of silence before standby */
    uint32_t fps;        /* render rate while in standby */
} geckon_set_idle_t;

typedef struct {
    geckon_msg_type_t type;
    union {
        geckon_set_color_t      set_color;
        geckon_set_config_t     set_config;
        geckon_set_animation_t  set_animation;
        geckon_set_brightness_t set_brightness;
        geckon_set_idle_t       set_idle;
    };
} geckon_message_t;

/* What the device reports about itself over the TX characteristic. The app
 * reads this rather than assuming a layout — it cannot otherwise know how the
 * strip is split, because the split is persisted in flash on this side. */
typedef struct {
    uint64_t device_id;        /* FICR DEVICEID — stable across reboots */
    uint32_t firmware_version;
    uint32_t total_cells;
    uint32_t leds_per_cell;
    uint32_t led_count;        /* physical strip length */
    uint32_t grid_width;       /* cells per row; rows = total_cells / this */
    const char *board_name;    /* build-time board profile, NUL-terminated */
} geckon_device_info_t;

/* Longest board name that will be transmitted. A name is a label, not data —
 * anything past this is dropped rather than allowed to push the message over
 * what one notify can carry. */
#define GECKON_BOARD_NAME_MAX_LEN 24

/* Largest DeviceInfo encoding: a 64-bit device_id costs 10 varint bytes, the
 * five remaining scalars at most 1 tag + 5 value bytes each, the name 1 tag +
 * 1 length + its bytes, plus 2 bytes of outer frame.
 *
 * This also sizes the TX characteristic (geckon_ble.cpp). A read of any length
 * works — the stack splits it into ATT_READ_BLOB — but a notify only carries
 * MTU-3, so a peer that never negotiates past the 23-byte default sees the
 * push truncated and must fall back to reading. */
#define GECKON_DEVICE_INFO_MAX_LEN 72

bool geckon_proto_decode(const uint8_t *buf, size_t len, geckon_message_t *out);

/* Encodes DeviceInfo as GeckonMessage field 6.
 * Returns bytes written, or 0 when [cap] is too small. */
size_t geckon_proto_encode_device_info(const geckon_device_info_t *info,
                                       uint8_t *buf, size_t cap);
