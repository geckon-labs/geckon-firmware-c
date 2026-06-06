#include "animation.h"

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static geckon_rgb_t scale_color(geckon_rgb_t c, float f)
{
    f = clampf(f, 0.0f, 1.0f);
    /* C++ aggregate init (no compound-literal cast needed) */
    return geckon_rgb_t{
        static_cast<uint8_t>(c.r * f),
        static_cast<uint8_t>(c.g * f),
        static_cast<uint8_t>(c.b * f),
    };
}

/* Maps progress 0..1 → brightness 0..1 via 4t(1-t) parabola */
static float breathing_curve(float t) { return 4.0f * t * (1.0f - t); }

static geckon_rgb_t hsv_to_rgb(float h, float s, float v)
{
    float   h6 = h * 6.0f;
    int     hi = static_cast<int>(h6) % 6;
    float   f  = h6 - static_cast<int>(h6);
    uint8_t p  = static_cast<uint8_t>(v * (1.0f - s)             * 255.0f);
    uint8_t q  = static_cast<uint8_t>(v * (1.0f - f * s)         * 255.0f);
    uint8_t t  = static_cast<uint8_t>(v * (1.0f - (1.0f - f) * s)* 255.0f);
    uint8_t v8 = static_cast<uint8_t>(v * 255.0f);
    switch (hi) {
    case 0:  return geckon_rgb_t{v8, t,  p };
    case 1:  return geckon_rgb_t{q,  v8, p };
    case 2:  return geckon_rgb_t{p,  v8, t };
    case 3:  return geckon_rgb_t{p,  q,  v8};
    case 4:  return geckon_rgb_t{t,  p,  v8};
    default: return geckon_rgb_t{v8, p,  q };
    }
}

void anim_init_static(anim_state_t *s, geckon_rgb_t color)
{
    anim_init(s, ANIM_STATIC, color, 1);
}

void anim_init(anim_state_t *s, anim_effect_t effect, geckon_rgb_t color, uint8_t speed)
{
    s->effect     = effect;
    s->target     = color;
    s->progress   = 0.0f;
    s->speed      = speed == 0 ? 1 : speed;
    s->brightness = 255;
}

geckon_rgb_t anim_tick(anim_state_t *s, float dt)
{
    float        step = dt * s->speed;
    geckon_rgb_t color;

    switch (s->effect) {
    case ANIM_STATIC:
        color = s->target;
        break;

    case ANIM_BREATHING:
        s->progress += step;
        if (s->progress >= 1.0f) s->progress -= 1.0f;
        color = scale_color(s->target, breathing_curve(s->progress));
        break;

    case ANIM_RAINBOW:
        s->progress += step * 0.5f;
        if (s->progress >= 1.0f) s->progress -= 1.0f;
        color = hsv_to_rgb(s->progress, 1.0f, 1.0f);
        break;

    case ANIM_SWEEP:
        s->progress += step;
        if (s->progress >= 1.0f) s->progress -= 1.0f;
        color = scale_color(s->target, s->progress);
        break;

    case ANIM_FADE_IN:
        s->progress += step;
        if (s->progress >= 1.0f) {
            s->progress = 1.0f;
            s->effect   = ANIM_STATIC;
        }
        color = scale_color(s->target, s->progress);
        break;

    default:
        color = s->target;
        break;
    }

    if (s->brightness < 255) {
        color = scale_color(color, s->brightness / 255.0f);
    }
    return color;
}

anim_effect_t anim_effect_from_id(uint32_t id)
{
    switch (id) {
    case 1:  return ANIM_BREATHING;
    case 2:  return ANIM_RAINBOW;
    case 3:  return ANIM_SWEEP;
    case 4:  return ANIM_FADE_IN;
    default: return ANIM_STATIC;
    }
}
