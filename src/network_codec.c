#include "network_codec.h"

unsigned lc_net_group_count(const LcNetGroup *g, unsigned capacity) {
    return g->per_player ? capacity : g->count;
}
static unsigned width(LcNetType type) {
    switch (type) {
    case LC_NET_BOOL: return sizeof(bool);
    case LC_NET_U8: return 1;
    case LC_NET_U16: return 2;
    case LC_NET_U32: case LC_NET_I32: case LC_NET_F32: case LC_NET_Q16: return 4;
    default: return 0;
    }
}
static uint32_t hash_word(uint32_t hash, uint32_t word) {
    for (unsigned i = 0; i < 4; ++i) hash = (hash ^ ((word >> (i * 8)) & 255)) * 16777619u;
    return hash;
}
uint32_t lc_net_protocol(const LcGame *game, unsigned capacity) {
    if (!game || !game->id || game->api != LC_API || !game->state_size ||
        capacity < 1 || capacity > LC_PLAYERS) return 0;
    const LcNetwork *s = &game->network;
    if (!s->revision || !s->actions || !s->groups || !s->group_count || s->group_count > LC_NET_GROUPS)
        return 0;
    /* Adapter wire revision: fixed registry slots replace transmitted indices. */
    uint32_t h = hash_word(hash_word(2166136261u, 2), LC_API);
    for (const unsigned char *p = (const unsigned char *)game->id; *p; ++p) h = (h ^ *p) * 16777619u;
    h = hash_word(h, s->revision);
    h = hash_word(h, s->actions);
    h = hash_word(h, s->aim);
    h = hash_word(h, capacity);
    h = hash_word(h, s->group_count);
    unsigned records = 0;
    for (unsigned i = 0; i < s->group_count; ++i) {
        const LcNetGroup *g = s->groups + i;
        unsigned count = lc_net_group_count(g, capacity);
        if (!count || count > LC_NET_RECORDS - records || !g->stride || !g->fields ||
            !g->field_count || g->field_count > LC_NET_FIELDS || (g->owner_only && !g->per_player) ||
            g->offset > game->state_size || count > (game->state_size - g->offset) / g->stride) return 0;
        records += count;
        h = hash_word(h, count);
        h = hash_word(h, g->per_player | (g->owner_only << 1));
        h = hash_word(h, g->field_count);
        for (unsigned j = 0; j < g->field_count; ++j) {
            const LcNetField *f = g->fields + j;
            unsigned bytes = width(f->type);
            if (!bytes || f->offset > g->stride || bytes > g->stride - f->offset) return 0;
            if (f->type == LC_NET_Q16 && (!isfinite(f->low) || !isfinite(f->high) ||
                !(f->high > f->low) || !isfinite(f->high - f->low))) return 0;
            /* Overlaps are almost always an incorrect member or duplicate declaration. */
            for (unsigned k = 0; k < j; ++k) {
                const LcNetField *p = g->fields + k;
                if (f->offset < p->offset + width(p->type) && p->offset < f->offset + bytes) return 0;
            }
            h = hash_word(h, f->type | (f->reset << 8));
            if (f->type == LC_NET_Q16) {
                uint32_t lo, hi;
                memcpy(&lo, &f->low, 4); memcpy(&hi, &f->high, 4);
                h = hash_word(hash_word(h, lo), hi);
            }
        }
    }
    return h ? h : 1;
}
bool lc_net_record_pack(const LcNetGroup *g, const void *state, unsigned index,
                        uint32_t epoch, NetRecord *out) {
    if (!g || !state || !out || !epoch || g->field_count > LC_NET_FIELDS) return false;
    NetRecord r = {.epoch = epoch, .index = (uint16_t)index};
    const uint8_t *base = (const uint8_t *)state + g->offset + index * g->stride;
    for (unsigned i = 0; i < g->field_count; ++i) {
        const LcNetField *f = g->fields + i;
        if (f->type == LC_NET_Q16 || f->type == LC_NET_F32) {
            float value;
            memcpy(&value, base + f->offset, 4);
            if (!isfinite(value)) return false;
            if (f->type == LC_NET_F32) r.values[i].f = value;
            else {
                if (value < f->low || value > f->high) return false;
                double code = ((double)value - f->low) * 65535.0 / ((double)f->high - f->low);
                r.values[i].q = (uint16_t)lround(code);
            }
        } else memcpy(&r.values[i], base + f->offset, width(f->type));
    }
    *out = r;
    return true;
}
void lc_net_record_apply(const LcNetGroup *g, const NetRecord *r, void *state) {
    uint8_t *base = (uint8_t *)state + g->offset + r->index * g->stride;
    for (unsigned i = 0; i < g->field_count; ++i) {
        const LcNetField *f = g->fields + i;
        if (f->type == LC_NET_Q16) {
            float v = (float)(f->low + (double)r->values[i].q * ((double)f->high - f->low) / 65535.0);
            memcpy(base + f->offset, &v, 4);
        } else memcpy(base + f->offset, &r->values[i], width(f->type));
    }
}
static unsigned action_bytes(uint32_t actions) {
    unsigned n = 0;
    for (; actions; actions &= actions - 1) ++n;
    return (n + 7) / 8;
}
static void put(uint8_t **p, uint32_t value, unsigned n) {
    for (unsigned i = 0; i < n; ++i) *(*p)++ = (uint8_t)(value >> (i * 8));
}
static uint32_t get(const uint8_t **p, unsigned n) {
    uint32_t v = 0;
    for (unsigned i = 0; i < n; ++i) v |= (uint32_t)*(*p)++ << (i * 8);
    return v;
}
static uint32_t dense(uint32_t mask, uint32_t allowed) {
    uint32_t v = 0;
    unsigned at = 0;
    for (unsigned i = 0; i < 32; ++i) if (allowed & (UINT32_C(1) << i)) {
        if (mask & (UINT32_C(1) << i)) v |= UINT32_C(1) << at;
        ++at;
    }
    return v;
}
static uint32_t expand(uint32_t value, uint32_t allowed) {
    uint32_t v = 0;
    unsigned at = 0;
    for (unsigned i = 0; i < 32; ++i) if (allowed & (UINT32_C(1) << i)) {
        if (value & (UINT32_C(1) << at)) v |= UINT32_C(1) << i;
        ++at;
    }
    return v;
}
size_t lc_net_input_pack(const LcNetwork *s, uint32_t epoch, LcInput in, uint8_t out[LC_NET_INPUT_MAX]) {
    if (!s || !s->actions || !epoch || !out ||
        (s->aim && (!isfinite(in.yaw) || !isfinite(in.pitch) || fabsf(in.pitch) > LC_PI * .5f))) return 0;
    if (!in.active) in = (LcInput){0};
    /* The host's physical map may expose more actions than this game uses. */
    in.held &= s->actions; in.pressed &= s->actions; in.released &= s->actions;
    uint8_t *p = out;
    put(&p, epoch, 4); put(&p, in.active, 1);
    unsigned bytes = action_bytes(s->actions);
    put(&p, dense(in.held, s->actions), bytes);
    put(&p, dense(in.pressed, s->actions), bytes);
    put(&p, dense(in.released, s->actions), bytes);
    if (s->aim) {
        put(&p, (uint16_t)lround((remainderf(in.yaw, 2 * LC_PI) + LC_PI) * (65535.0 / (2 * LC_PI))), 2);
        put(&p, (uint16_t)lround((in.pitch + LC_PI * .5f) * (65535.0 / LC_PI)), 2);
    }
    return (size_t)(p - out);
}
bool lc_net_input_read(const LcNetwork *s, uint32_t epoch, const uint8_t *data, size_t size, LcInput *out) {
    if (!s || !s->actions || !epoch || !data || !out) return false;
    unsigned bytes = action_bytes(s->actions);
    if (size != 5 + bytes * 3 + (s->aim ? 4 : 0)) return false;
    const uint8_t *p = data;
    if (get(&p, 4) != epoch) return false;
    unsigned flags = get(&p, 1);
    if (flags > 1) return false;
    LcInput in = {.active = flags != 0};
    uint32_t masks[3];
    for (unsigned i = 0; i < 3; ++i) {
        uint32_t value = get(&p, bytes);
        masks[i] = expand(value, s->actions);
        if (dense(masks[i], s->actions) != value) return false;
    }
    in.held = masks[0]; in.pressed = masks[1]; in.released = masks[2];
    if (s->aim) {
        in.yaw = (float)(get(&p, 2) * (2 * LC_PI / 65535.0) - LC_PI);
        in.pitch = (float)(get(&p, 2) * (LC_PI / 65535.0) - LC_PI * .5f);
    }
    if (!in.active && (in.held || in.pressed || in.released)) return false;
    *out = in;
    return true;
}
