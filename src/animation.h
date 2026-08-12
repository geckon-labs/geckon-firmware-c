#pragma once
#include <stdint.h>

typedef struct { uint8_t r, g, b; } geckon_rgb_t;

typedef enum {
    ANIM_STATIC    = 0,
    ANIM_BREATHING = 1,
    ANIM_RAINBOW   = 2,
    ANIM_SWEEP     = 3,
    ANIM_FADE_IN   = 4,
    ANIM_COMET     = 5,
    ANIM_TWINKLE   = 6,
    ANIM_FIRE      = 7,
    ANIM_AURORA    = 8,
} anim_effect_t;

/* Where a cell sits in the animation relative to its neighbours.
 *
 * Every effect below is a function of time; this is the second axis, and it is
 * what separates "the whole box breathes together" from "the breath travels
 * along the strip". The app used to get the travelling variant only by writing
 * each cell separately, which cost 36 BLE writes and drifted out of step; the
 * firmware derives it from the cell's own position now, so both variants are a
 * single broadcast.
 *
 * ANIM_COMET and ANIM_AURORA read position directly and ignore this — a comet
 * with no sense of place is just a blink.                                    */
typedef enum {
    ANIM_PHASE_SYNC    = 0,  /* every cell in step */
    ANIM_PHASE_WAVE    = 1,  /* offset by position — travels end to end */
    ANIM_PHASE_MIRROR  = 2,  /* offset by distance from centre — opens outward */
    ANIM_PHASE_SCATTER = 3,  /* offset pseudo-randomly, stable per cell */
} anim_phase_t;

typedef struct {
    anim_effect_t effect;
    geckon_rgb_t  target;
    float         progress;
    /* 0..1 along the physical strip. A property of the cell, not of the
     * animation, so anim_init() leaves it alone. */
    float         pos;
    /* [target]'s hue, cached at init so the palette effects do not convert on
     * every cell of every frame. */
    float         hue;
    /* Per-cell PRNG state for the effects that need to look uncorrelated.
     * Seeded from [pos], so two cells never flicker in lockstep. */
    uint16_t      rng;
    uint8_t       phase;      /* anim_phase_t */
    uint8_t       speed;
    uint8_t       brightness;
} anim_state_t;

/* Fixes where this cell sits on the strip. Call once per cell at startup,
 * before any anim_init(); the value survives every later command. */
void          anim_set_position(anim_state_t *s, float pos);

void          anim_init_static(anim_state_t *s, geckon_rgb_t color);
void          anim_init(anim_state_t *s, anim_effect_t effect, geckon_rgb_t color,
                        uint8_t speed, anim_phase_t phase);
geckon_rgb_t  anim_tick(anim_state_t *s, float dt);
anim_effect_t anim_effect_from_id(uint32_t id);
anim_phase_t  anim_phase_from_id(uint32_t id);
