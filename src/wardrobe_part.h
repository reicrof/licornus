#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static inline uint32_t wardrobe_u32(const unsigned char *p) {
    uint32_t value;
    memcpy(&value, p, sizeof value);
    return value;
}
// Same limits as the assembled mesh. Always bound both streams before reading indices.
static inline bool wardrobe_part_valid(const unsigned char *bytes, size_t size) {
    if (!bytes || size < 8) {
        return false;
    }
    uint32_t n = wardrobe_u32(bytes), t = wardrobe_u32(bytes + 4);
    if (!n || !t || n >= 200000 || t > 1200000 || t % 3 || size != 8 + 52 * n + 4 * t) {
        return false;
    }
    const unsigned char *indices = bytes + 8 + 52 * n;
    for (uint32_t k = 0; k < t; k++) {
        if (wardrobe_u32(indices + 4 * k) >= n) {
            return false;
        }
    }
    return true;
}
