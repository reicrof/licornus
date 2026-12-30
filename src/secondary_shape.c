#include "secondary_shape.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "secondary_breast_morphs.inc"

static float size_smooth(float lo, float hi, float p) {
    float t = fmaxf(0, fminf(1, (p - lo) / (hi - lo)));
    return t * t * (3 - 2 * t);
}
static void size_velocity(const float p[3], bool female, float v[3]) {
    float x = p[0], y = p[1], z = p[2], mask, anchor[3];
    (void)female;
    mask = size_smooth(.10f, .17f, z) * size_smooth(.58f, .69f, y) * (1 - size_smooth(.79f, .90f, y)) *
           (1 - size_smooth(.065f, .145f, fabsf(x)));
    anchor[0] = 0;
    anchor[1] = .775f;
    anchor[2] = .075f;
    for (unsigned d = 0; d < 3; ++d) {
        v[d] = mask * (p[d] - anchor[d]);
    }
}
void secondary_shape_chest_profile(float size, float out[6]) {
    unsigned k = size <= .6f ? 0 : 1;
    const float *a = breast_chest_targets[k], *b = breast_chest_targets[k + 1];
    float t = fmaxf(0, fminf(1, (size - a[0]) / (b[0] - a[0])));
    for (unsigned i = 0; i < 6; ++i) {
        out[i] = a[i + 1] + t * (b[i + 1] - a[i + 1]);
    }
}
void secondary_shape_resize_male_point(float size, const float from[3], float to[3]) {
    memcpy(to, from, 3 * sizeof(float));
    if (size == 1) {
        return;
    }
    float h = logf(size) / 12;
    for (unsigned step = 0; step < 12; ++step) {
        float a[3], b[3], c[3], d[3], p[3];
        size_velocity(to, false, a);
        for (unsigned j = 0; j < 3; ++j) {
            p[j] = to[j] + h * .5f * a[j];
        }
        size_velocity(p, false, b);
        for (unsigned j = 0; j < 3; ++j) {
            p[j] = to[j] + h * .5f * b[j];
        }
        size_velocity(p, false, c);
        for (unsigned j = 0; j < 3; ++j) {
            p[j] = to[j] + h * c[j];
        }
        size_velocity(p, false, d);
        for (unsigned j = 0; j < 3; ++j) {
            to[j] += h * (a[j] + 2 * b[j] + 2 * c[j] + d[j]) / 6;
        }
    }
}

static uint32_t word(const void *p) {
    uint32_t value;
    memcpy(&value, p, sizeof value);
    return value;
}
static unsigned char *read_file(const char *path, size_t *bytes) {
    *bytes = 0;
    FILE *file = fopen(path, "rb");
    if (!file) {
        return NULL;
    }
    unsigned char *data = NULL;
    if (!fseek(file, 0, SEEK_END)) {
        long n = ftell(file);
        if (n > 0 && n <= 32 * 1024 * 1024 && !fseek(file, 0, SEEK_SET)) {
            data = malloc((size_t)n);
            if (data && fread(data, 1, (size_t)n, file) == (size_t)n) {
                *bytes = (size_t)n;
            } else {
                free(data);
                data = NULL;
            }
        }
    }
    fclose(file);
    return data;
}
static uint32_t checksum(const unsigned char *data, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) {
        h = (h ^ data[i]) * 16777619u;
    }
    return h;
}
void secondary_shape_release(SecondaryShape *s) {
    free(s->body);
    free(s->records);
    *s = (SecondaryShape){0};
}
bool secondary_shape_load(SecondaryShape *out, const char *body, const char *sizes) {
    SecondaryShape s = {0};
    size_t n = 0;
    unsigned char *data = read_file(sizes, &n);
    s.body = read_file(body, &s.bytes);
    _Static_assert(sizeof(SecondarySizeVertex) == 140, "Size stream record layout");
    if (!data || n < 36 || !s.body || s.bytes < 8) {
        goto fail;
    }
    size_t header = 36;
    if (!memcmp(data, "SSZ2", 4)) {
        if (n < 40 || word(data + 16) != 1) {
            goto fail;
        }
        s.direct_morph = true;
        header = 40;
    } else if (memcmp(data, "SSZ1", 4)) {
        goto fail;
    }
    s.vertices = word(s.body);
    s.indices = word(s.body + 4);
    s.count = word(data + 8);
    if (!s.vertices || s.vertices > 200000 || !s.indices || s.indices > 1500000 || s.indices % 3 ||
        s.bytes != 8 + 52u * s.vertices + 4u * s.indices || word(data + 4) != s.vertices || !s.count ||
        s.count > s.vertices || n != header + s.count * sizeof *s.records ||
        word(data + 12) != checksum(s.body, s.bytes)) {
        goto fail;
    }
    for (unsigned i = 0; i < s.indices; ++i) {
        if (word(s.body + 8 + 52u * s.vertices + 4u * i) >= s.vertices) {
            goto fail;
        }
    }
    memcpy(s.keys, data + header - 20, sizeof s.keys);
    for (unsigned k = 0; k < SECONDARY_SIZE_KEYS; ++k) {
        if (!isfinite(s.keys[k]) || s.keys[k] < .3f || s.keys[k] > 1.5f ||
            (k && s.keys[k] <= s.keys[k - 1])) {
            goto fail;
        }
    }
    if (s.direct_morph ? (s.keys[0] != .3f || s.keys[2] != .6f || s.keys[4] != 1)
                       : (s.keys[0] != .6f || s.keys[2] != 1 || s.keys[4] != 1.5f)) {
        goto fail;
    }
    s.records = malloc(s.count * sizeof *s.records);
    if (!s.records) {
        goto fail;
    }
    memcpy(s.records, data + header, s.count * sizeof *s.records);
    for (unsigned i = 0; i < s.count; ++i) {
        const SecondarySizeVertex *v = &s.records[i];
        if (v->vertex >= s.vertices || (i && v->vertex <= s.records[i - 1].vertex) ||
            !isfinite(v->influence) || v->influence < 0 || v->influence > 1.00001f) {
            goto fail;
        }
        for (unsigned d = 0; d < 3; ++d) {
            if (!isfinite(v->anchor[d])) {
                goto fail;
            }
        }
        for (unsigned k = 0; k < SECONDARY_SIZE_KEYS; ++k) {
            float norm = 0;
            for (unsigned d = 0; d < 6; ++d) {
                if (!isfinite(v->sample[k][d])) {
                    goto fail;
                }
                if (d >= 3) {
                    norm += v->sample[k][d] * v->sample[k][d];
                }
            }
            if (norm < .9f || norm > 1.1f) {
                goto fail;
            }
        }
    }
    free(data);
    *out = s;
    return true;
fail:
    free(data);
    secondary_shape_release(&s);
    return false;
}
bool secondary_shape_sample(const SecondaryShape *s, float size, unsigned char **out) {
    if (!out) {
        return false;
    }
    *out = NULL;
    if (!s || !s->body || !s->records || !isfinite(size) || size < s->keys[0] || size > s->keys[4]) {
        return false;
    }
    unsigned k = 0;
    while (k < SECONDARY_SIZE_KEYS - 2 && size > s->keys[k + 1]) {
        ++k;
    }
    float t = (size - s->keys[k]) / (s->keys[k + 1] - s->keys[k]);
    unsigned char *body = malloc(s->bytes);
    if (!body) {
        return false;
    }
    memcpy(body, s->body, s->bytes);
    for (unsigned i = 0; i < s->count; ++i) {
        const SecondarySizeVertex *v = &s->records[i];
        float sample[6], norm = 0;
        for (unsigned d = 0; d < 6; ++d) {
            sample[d] = v->sample[k][d] + t * (v->sample[k + 1][d] - v->sample[k][d]);
            if (d < 3 && !s->direct_morph) {
                // Invert the weighted uniform size transform. The resulting
                // skinned rest surface is the authored round shape, including
                // across the attachment where secondary weights fade to zero.
                sample[d] = (sample[d] + (size - 1) * v->anchor[d]) / (1 + (size - 1) * v->influence);
            } else if (d >= 3) {
                norm += sample[d] * sample[d];
            }
        }
        if (!(norm > 1e-8f)) {
            free(body);
            return false;
        }
        for (unsigned d = 3; d < 6; ++d) {
            sample[d] /= sqrtf(norm);
        }
        memcpy(body + 8 + 52u * v->vertex, sample, sizeof sample);
    }
    *out = body;
    return true;
}
