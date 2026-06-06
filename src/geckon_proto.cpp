#include "geckon_proto.h"

static bool read_varint(const uint8_t *buf, size_t len, size_t *pos, uint64_t *out)
{
    uint64_t result = 0;
    int      shift  = 0;
    while (*pos < len) {
        uint8_t b = buf[(*pos)++];
        result |= static_cast<uint64_t>(b & 0x7F) << shift;
        if (!(b & 0x80)) { *out = result; return true; }
        shift += 7;
        if (shift > 63) return false;
    }
    return false;
}

static bool decode_set_color(const uint8_t *b, size_t n, geckon_set_color_t *o)
{
    size_t pos = 0;
    while (pos < n) {
        uint64_t tag, val;
        if (!read_varint(b, n, &pos, &tag)) return false;
        if ((tag & 7) != 0)                  return false;
        if (!read_varint(b, n, &pos, &val)) return false;
        switch (tag >> 3) {
        case 1: o->cell_index = static_cast<uint32_t>(val); break;
        case 2: o->r          = static_cast<uint32_t>(val); break;
        case 3: o->g          = static_cast<uint32_t>(val); break;
        case 4: o->b          = static_cast<uint32_t>(val); break;
        }
    }
    return true;
}

static bool decode_set_config(const uint8_t *b, size_t n, geckon_set_config_t *o)
{
    size_t pos = 0;
    while (pos < n) {
        uint64_t tag, val;
        if (!read_varint(b, n, &pos, &tag)) return false;
        if ((tag & 7) != 0)                  return false;
        if (!read_varint(b, n, &pos, &val)) return false;
        switch (tag >> 3) {
        case 1: o->total_cells   = static_cast<uint32_t>(val); break;
        case 2: o->leds_per_cell = static_cast<uint32_t>(val); break;
        }
    }
    return true;
}

static bool decode_set_animation(const uint8_t *b, size_t n, geckon_set_animation_t *o)
{
    size_t pos = 0;
    while (pos < n) {
        uint64_t tag, val;
        if (!read_varint(b, n, &pos, &tag)) return false;
        if ((tag & 7) != 0)                  return false;
        if (!read_varint(b, n, &pos, &val)) return false;
        switch (tag >> 3) {
        case 1: o->cell_index = static_cast<uint32_t>(val); break;
        case 2: o->effect     = static_cast<uint32_t>(val); break;
        case 3: o->r          = static_cast<uint32_t>(val); break;
        case 4: o->g          = static_cast<uint32_t>(val); break;
        case 5: o->b          = static_cast<uint32_t>(val); break;
        case 6: o->speed      = static_cast<uint32_t>(val); break;
        }
    }
    return true;
}

static bool decode_set_brightness(const uint8_t *b, size_t n, geckon_set_brightness_t *o)
{
    size_t pos = 0;
    while (pos < n) {
        uint64_t tag, val;
        if (!read_varint(b, n, &pos, &tag)) return false;
        if ((tag & 7) != 0)                  return false;
        if (!read_varint(b, n, &pos, &val)) return false;
        switch (tag >> 3) {
        case 1: o->cell_index = static_cast<uint32_t>(val); break;
        case 2: o->brightness = static_cast<uint32_t>(val); break;
        }
    }
    return true;
}

bool geckon_proto_decode(const uint8_t *buf, size_t len, geckon_message_t *out)
{
    out->type = GECKON_MSG_NONE;
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag, submsg_len;
        if (!read_varint(buf, len, &pos, &tag))        return false;
        if ((tag & 7) != 2)                             return false; /* length-delimited */
        if (!read_varint(buf, len, &pos, &submsg_len))  return false;
        if (pos + submsg_len > len)                     return false;

        const uint8_t *sub   = &buf[pos];
        size_t         sub_n = static_cast<size_t>(submsg_len);
        pos += sub_n;

        switch (tag >> 3) {
        case 1: out->type = GECKON_MSG_SET_COLOR;
                return decode_set_color(sub, sub_n, &out->set_color);
        case 2: out->type = GECKON_MSG_SET_CONFIG;
                return decode_set_config(sub, sub_n, &out->set_config);
        case 3: out->type = GECKON_MSG_SET_ANIMATION;
                return decode_set_animation(sub, sub_n, &out->set_animation);
        case 4: out->type = GECKON_MSG_SET_BRIGHTNESS;
                return decode_set_brightness(sub, sub_n, &out->set_brightness);
        }
    }
    return false;
}
