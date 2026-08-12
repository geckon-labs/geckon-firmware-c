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
    /* Zeroed first, for the reason spelled out in decode_set_idle() below:
     * proto3 omits a field left at its default, and the message structs share
     * one union, so an absent field otherwise reads as whatever the previous
     * command wrote. `phase = SYNC` is the default and by far the common case,
     * so without this an effect sent after a Wave one would inherit the Wave. */
    o->cell_index = 0; o->effect = 0;
    o->r = 0; o->g = 0; o->b = 0;
    o->speed = 0; o->phase = 0;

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
        case 7: o->phase      = static_cast<uint32_t>(val); break;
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

static bool decode_set_idle(const uint8_t *b, size_t n, geckon_set_idle_t *o)
{
    /* Zeroed first, unlike the decoders above. proto3 omits a field left at
     * its default, and `enabled = false` is exactly the value that matters
     * here — an absent field would otherwise leave whatever the previous
     * message wrote into the shared union. Zero is also the safe reading: it
     * clamps to the minimum timeout and framerate below. */
    o->enabled = 0; o->timeout_s = 0; o->fps = 0;

    size_t pos = 0;
    while (pos < n) {
        uint64_t tag, val;
        if (!read_varint(b, n, &pos, &tag)) return false;
        if ((tag & 7) != 0)                  return false;
        if (!read_varint(b, n, &pos, &val)) return false;
        switch (tag >> 3) {
        case 1: o->enabled   = static_cast<uint32_t>(val); break;
        case 2: o->timeout_s = static_cast<uint32_t>(val); break;
        case 3: o->fps       = static_cast<uint32_t>(val); break;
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
        case 5: /* GetDeviceInfo carries no fields — presence is the request */
                out->type = GECKON_MSG_GET_DEVICE_INFO;
                return true;
        /* 6 is DeviceInfo, which this device sends and never receives. */
        case 7: out->type = GECKON_MSG_SET_IDLE;
                return decode_set_idle(sub, sub_n, &out->set_idle);
        }
    }
    return false;
}

/* ---- Encoding --------------------------------------------------------- */

static size_t write_varint(uint8_t *buf, size_t cap, size_t pos, uint64_t v)
{
    while (v > 0x7F) {
        if (pos >= cap) return cap + 1;   /* overflow — caller detects */
        buf[pos++] = static_cast<uint8_t>((v & 0x7F) | 0x80);
        v >>= 7;
    }
    if (pos >= cap) return cap + 1;
    buf[pos++] = static_cast<uint8_t>(v & 0x7F);
    return pos;
}

/* Writes one wire-type-0 field (tag + value). */
static size_t write_field(uint8_t *buf, size_t cap, size_t pos,
                          uint32_t field_no, uint64_t value)
{
    pos = write_varint(buf, cap, pos, static_cast<uint64_t>(field_no) << 3);
    if (pos > cap) return pos;
    return write_varint(buf, cap, pos, value);
}

/* Writes one wire-type-2 field (tag + length + bytes). */
static size_t write_string(uint8_t *buf, size_t cap, size_t pos,
                           uint32_t field_no, const char *s, size_t max_len)
{
    size_t len = 0;
    while (s != nullptr && s[len] != '\0' && len < max_len) len++;

    pos = write_varint(buf, cap, pos, (static_cast<uint64_t>(field_no) << 3) | 2u);
    if (pos > cap) return pos;
    pos = write_varint(buf, cap, pos, len);
    if (pos > cap || pos + len > cap) return cap + 1;

    for (size_t i = 0; i < len; i++) buf[pos + i] = static_cast<uint8_t>(s[i]);
    return pos + len;
}

size_t geckon_proto_encode_device_info(const geckon_device_info_t *info,
                                       uint8_t *buf, size_t cap)
{
    /* Build the sub-message first — the outer length prefix is only known
     * once its encoded size is. */
    uint8_t inner[GECKON_DEVICE_INFO_MAX_LEN];
    size_t  n = 0;

    n = write_field(inner, sizeof(inner), n, 1, info->device_id);
    n = write_field(inner, sizeof(inner), n, 2, info->firmware_version);
    n = write_field(inner, sizeof(inner), n, 3, info->total_cells);
    n = write_field(inner, sizeof(inner), n, 4, info->leds_per_cell);
    n = write_field(inner, sizeof(inner), n, 5, info->led_count);
    n = write_field(inner, sizeof(inner), n, 6, info->grid_width);
    n = write_string(inner, sizeof(inner), n, 7, info->board_name,
                     GECKON_BOARD_NAME_MAX_LEN);
    if (n > sizeof(inner)) return 0;

    /* Outer: GeckonMessage field 6, wire type 2 */
    size_t pos = 0;
    pos = write_varint(buf, cap, pos, (6u << 3) | 2u);
    pos = write_varint(buf, cap, pos, n);
    if (pos > cap || pos + n > cap) return 0;

    for (size_t i = 0; i < n; i++) buf[pos + i] = inner[i];
    return pos + n;
}
