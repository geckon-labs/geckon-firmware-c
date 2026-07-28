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
} geckon_set_animation_t;

typedef struct {
    uint32_t cell_index;
    uint32_t brightness;
} geckon_set_brightness_t;

typedef struct {
    geckon_msg_type_t type;
    union {
        geckon_set_color_t      set_color;
        geckon_set_config_t     set_config;
        geckon_set_animation_t  set_animation;
        geckon_set_brightness_t set_brightness;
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
} geckon_device_info_t;

/* Largest DeviceInfo encoding: a 64-bit device_id costs 10 varint bytes, each
 * remaining field at most 1 tag + 5 value bytes, plus 2 bytes of outer frame. */
#define GECKON_DEVICE_INFO_MAX_LEN 40

bool geckon_proto_decode(const uint8_t *buf, size_t len, geckon_message_t *out);

/* Encodes DeviceInfo as GeckonMessage field 6.
 * Returns bytes written, or 0 when [cap] is too small. */
size_t geckon_proto_encode_device_info(const geckon_device_info_t *info,
                                       uint8_t *buf, size_t cap);
