#include "animation.h"
#include <math.h>

static const float kTwoPi = 6.28318530718f;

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

/* Fractional part, always positive — the effects below all cycle on 0..1. */
static float fract(float t)
{
    t -= floorf(t);
    return t < 0.0f ? t + 1.0f : t;
}

/* xorshift16. Small, and good enough to keep 36 cells from flickering in
 * visible lockstep — which is the only property that matters here. */
static uint16_t rnd16(uint16_t x)
{
    x ^= static_cast<uint16_t>(x << 7);
    x ^= static_cast<uint16_t>(x >> 9);
    x ^= static_cast<uint16_t>(x << 8);
    return x == 0 ? 0x2545 : x;
}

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

/* Hue only — the palette effects re-derive their own saturation and value, so
 * a full RGB→HSV would throw both away. Grey returns 0, which reads as red;
 * that is the documented cost of asking for Aurora on a white cell. */
static float rgb_to_hue(geckon_rgb_t c)
{
    float r = c.r / 255.0f, g = c.g / 255.0f, b = c.b / 255.0f;
    float mx = fmaxf(r, fmaxf(g, b));
    float mn = fminf(r, fminf(g, b));
    float d  = mx - mn;
    if (d <= 0.0f) return 0.0f;

    float h;
    if      (mx == r) h = (g - b) / d + (g < b ? 6.0f : 0.0f);
    else if (mx == g) h = (b - r) / d + 2.0f;
    else              h = (r - g) / d + 4.0f;
    return h / 6.0f;
}

/* How far through the cycle this cell runs ahead of cell zero.
 *
 * Scatter hashes [pos] rather than reading [rng]: rng advances every frame for
 * the flicker effects, and an offset that moves is not a phase, it is noise. */
static float phase_offset(const anim_state_t *s)
{
    switch (s->phase) {
    case ANIM_PHASE_WAVE:
        return s->pos;
    case ANIM_PHASE_MIRROR:
        return fabsf(s->pos - 0.5f) * 2.0f;
    case ANIM_PHASE_SCATTER: {
        uint16_t h = static_cast<uint16_t>(s->pos * 65535.0f) | 1u;
        h ^= static_cast<uint16_t>(h << 7);
        h ^= static_cast<uint16_t>(h >> 9);
        return (h & 0x3FF) / 1023.0f;
    }
    default:
        return 0.0f;
    }
}

/* This cell's place in the cycle, phase applied. */
static float phased(const anim_state_t *s)
{
    return fract(s->progress + phase_offset(s));
}

void anim_set_position(anim_state_t *s, float pos)
{
    s->pos = clampf(pos, 0.0f, 1.0f);
    /* Nonzero seed, distinct per cell — xorshift is a fixed point at 0. */
    s->rng = static_cast<uint16_t>(s->pos * 65535.0f) | 1u;
}

void anim_init_static(anim_state_t *s, geckon_rgb_t color)
{
    anim_init(s, ANIM_STATIC, color, 1, ANIM_PHASE_SYNC);
}

void anim_init(anim_state_t *s, anim_effect_t effect, geckon_rgb_t color,
               uint8_t speed, anim_phase_t phase)
{
    s->effect     = effect;
    s->target     = color;
    s->hue        = rgb_to_hue(color);
    s->progress   = 0.0f;
    s->phase      = static_cast<uint8_t>(phase);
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
        color = scale_color(s->target, breathing_curve(phased(s)));
        break;

    case ANIM_RAINBOW:
        s->progress += step * 0.5f;
        if (s->progress >= 1.0f) s->progress -= 1.0f;
        color = hsv_to_rgb(phased(s), 1.0f, 1.0f);
        break;

    case ANIM_SWEEP:
        s->progress += step;
        if (s->progress >= 1.0f) s->progress -= 1.0f;
        color = scale_color(s->target, phased(s));
        break;

    case ANIM_FADE_IN:
        s->progress += step;
        if (s->progress >= 1.0f) {
            s->progress = 1.0f;
            s->effect   = ANIM_STATIC;
        }
        color = scale_color(s->target, s->progress);
        break;

    /* A bright head running the length of the strip, trailing a tail that
     * falls off quadratically — squared rather than linear because a linear
     * tail reads as a smear, not as motion. Position is the effect, so this
     * one uses [pos] directly and ignores the phase mode. */
    case ANIM_COMET: {
        s->progress += step * 0.6f;
        if (s->progress >= 1.0f) s->progress -= 1.0f;

        const float tail = 0.35f;
        float       d    = fract(s->progress - s->pos);
        float       f    = d < tail ? (1.0f - d / tail) : 0.0f;
        color = scale_color(s->target, f * f);
        break;
    }

    /* Each cell sparks once per cycle at its own random moment over a dim
     * floor, so the strip glitters instead of blinking. */
    case ANIM_TWINKLE: {
        s->progress += step;
        if (s->progress >= 1.0f) {
            s->progress -= 1.0f;
            s->rng = rnd16(s->rng);   /* new spark time each cycle */
        }
        const float w     = 0.12f;
        float       peak  = (s->rng & 0xFF) / 255.0f;
        float       d     = fabsf(s->progress - peak);
        float       spark = d < w ? (1.0f - d / w) : 0.0f;
        color = scale_color(s->target, 0.10f + 0.90f * spark * spark);
        break;
    }

    /* Level random-walks between two draws rather than jumping to each one, so
     * the flicker is continuous instead of strobing. Hue rides the level: hot
     * cells run yellow, cooling ones fall back to deep red. Like Rainbow, the
     * palette is the effect — the target colour only sets the base hue. */
    case ANIM_FIRE: {
        s->progress += step * 1.6f;
        if (s->progress >= 1.0f) {
            s->progress -= 1.0f;
            s->rng = rnd16(s->rng);
        }
        float a     = (s->rng & 0xFF) / 255.0f;
        float b     = ((s->rng >> 8) & 0xFF) / 255.0f;
        float level = 0.35f + 0.65f * (a + (b - a) * s->progress);
        color = hsv_to_rgb(fract(s->hue + 0.09f * level),
                           1.0f - 0.25f * level,
                           level);
        break;
    }

    /* Two slow sines at unrelated frequencies, one riding position. They drift
     * in and out of alignment instead of repeating on a beat, which is what
     * makes it read as weather rather than as a loop. Positional by nature, so
     * the phase mode does not apply. */
    case ANIM_AURORA: {
        s->progress += step * 0.25f;
        if (s->progress >= 1.0f) s->progress -= 1.0f;

        float a = sinf(kTwoPi * (s->progress          + s->pos * 1.3f));
        float b = sinf(kTwoPi * (s->progress * 0.62f  + s->pos * 0.7f));
        float v = 0.45f + 0.40f * (0.5f + 0.5f * a * b);
        color = hsv_to_rgb(fract(s->hue + 0.10f * a + 0.05f * b), 0.85f, v);
        break;
    }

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
    case 5:  return ANIM_COMET;
    case 6:  return ANIM_TWINKLE;
    case 7:  return ANIM_FIRE;
    case 8:  return ANIM_AURORA;
    default: return ANIM_STATIC;
    }
}

anim_phase_t anim_phase_from_id(uint32_t id)
{
    switch (id) {
    case 1:  return ANIM_PHASE_WAVE;
    case 2:  return ANIM_PHASE_MIRROR;
    case 3:  return ANIM_PHASE_SCATTER;
    default: return ANIM_PHASE_SYNC;
    }
}
