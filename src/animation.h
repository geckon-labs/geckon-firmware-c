#pragma once
#include <stdint.h>

typedef struct { uint8_t r, g, b; } geckon_rgb_t;

typedef enum {
    ANIM_STATIC    = 0,
    ANIM_BREATHING = 1,
    ANIM_RAINBOW   = 2,
    ANIM_SWEEP     = 3,
    ANIM_FADE_IN   = 4,
} anim_effect_t;

typedef struct {
    anim_effect_t effect;
    geckon_rgb_t  target;
    float         progress;
    uint8_t       speed;
    uint8_t       brightness;
} anim_state_t;

void          anim_init_static(anim_state_t *s, geckon_rgb_t color);
void          anim_init(anim_state_t *s, anim_effect_t effect, geckon_rgb_t color, uint8_t speed);
geckon_rgb_t  anim_tick(anim_state_t *s, float dt);
anim_effect_t anim_effect_from_id(uint32_t id);
