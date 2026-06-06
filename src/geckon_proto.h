#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    GECKON_MSG_NONE = 0,
    GECKON_MSG_SET_COLOR,
    GECKON_MSG_SET_CONFIG,
    GECKON_MSG_SET_ANIMATION,
    GECKON_MSG_SET_BRIGHTNESS,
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

bool geckon_proto_decode(const uint8_t *buf, size_t len, geckon_message_t *out);
