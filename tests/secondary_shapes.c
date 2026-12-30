#include "../src/secondary_shape.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t word(const void *p) {
    uint32_t n;
    memcpy(&n, p, 4);
    return n;
}
static void face(const float *p, unsigned a, unsigned b, unsigned c, float n[3]) {
    float u[3], v[3];
    for (int d = 0; d < 3; ++d) {
        u[d] = p[b * 3 + d] - p[a * 3 + d];
        v[d] = p[c * 3 + d] - p[a * 3 + d];
    }
    for (int d = 0; d < 3; ++d) {
        n[d] = u[(d + 1) % 3] * v[(d + 2) % 3] - u[(d + 2) % 3] * v[(d + 1) % 3];
    }
}
static float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void dimensions(const float *positions, const float *reference, unsigned count, bool female,
                       float out[3]) {
    float lo[3] = {INFINITY, INFINITY, INFINITY}, hi[3] = {-INFINITY, -INFINITY, -INFINITY};
    unsigned selected = 0;
    for (unsigned i = 0; i < count; ++i) {
        const float *p = reference + i * 3;
        bool inside = female ? p[0] > .04f && p[0] < .17f && p[1] > 1.035f && p[1] < 1.17f && p[2] > .19f
                             : fabsf(p[0]) < .05f && p[1] > .69f && p[1] < .80f && p[2] > .145f;
        if (!inside) {
            continue;
        }
        ++selected;
        for (unsigned d = 0; d < 3; ++d) {
            lo[d] = fminf(lo[d], positions[i * 3 + d]);
            hi[d] = fmaxf(hi[d], positions[i * 3 + d]);
        }
    }
    assert(selected > 100);
    out[0] = hi[0] - lo[0];
    out[1] = hi[1] - lo[1];
    out[2] = hi[2] - (female ? .105f : .075f);
}
int main(int argc, char **argv) {
    assert(argc == 4);
    bool female = atoi(argv[3]) != 0;
    SecondaryShape s = {0};
    assert(secondary_shape_load(&s, argv[1], argv[2]));
    float *reference = malloc(s.vertices * 12), *positions = malloc(s.vertices * 12);
    float *last = calloc(s.vertices, 12);
    assert(s.direct_morph == female);
    assert(reference && positions);
    for (unsigned i = 0; i < s.vertices; ++i) {
        memcpy(reference + i * 3, s.body + 8 + i * 52, 12);
    }
    float baseline[3], previous[3] = {0}, endpoint[2][3];
    if (!female) {
        dimensions(reference, reference, s.vertices, false, baseline);
    }
    unsigned first_percent = female ? 30 : 60, last_percent = female ? 100 : 150;
    float previous_peak = 0;
    double previous_fullness = 0, previous_width = 0;
    unsigned char *sample = NULL;
    assert(!secondary_shape_sample(&s, NAN, &sample) && !sample);
    assert(!secondary_shape_sample(&s, s.keys[0] - .01f, &sample) && !sample);
    assert(!secondary_shape_sample(&s, s.keys[4] + .01f, &sample) && !sample);
    float *endpoint_area = female ? calloc(s.indices, sizeof(float)) : NULL;
    if (female) {
        assert(endpoint_area);
        for (unsigned k = 0; k < 3; ++k) {
            assert(secondary_shape_sample(&s, s.keys[k * 2], &sample));
            for (unsigned i = 0; i < s.vertices; ++i) {
                memcpy(positions + 3 * i, sample + 8 + 52 * i, 12);
            }
            for (unsigned i = 0; i < s.indices; i += 3) {
                const unsigned char *ix = s.body + 8 + 52 * s.vertices + 4 * i;
                float normal[3];
                face(positions, word(ix), word(ix + 4), word(ix + 8), normal);
                endpoint_area[k * (s.indices / 3) + i / 3] = dot(normal, normal);
            }
            free(sample);
        }
    }
    float minimum = 1;
    for (unsigned percent = first_percent; percent <= last_percent; ++percent) {
        float size = percent / 100.f;
        assert(secondary_shape_sample(&s, size, &sample));
        assert(!memcmp(sample, s.body, 8));
        assert(!memcmp(sample + 8 + s.vertices * 52, s.body + 8 + s.vertices * 52, s.indices * 4));
        for (unsigned i = 0; i < s.vertices; ++i) {
            float v[6];
            memcpy(v, sample + 8 + i * 52, sizeof v);
            for (unsigned d = 0; d < 6; ++d) {
                assert(isfinite(v[d]));
            }
            assert(fabsf(dot(v + 3, v + 3) - 1) < .01f);
            // UVs, joints and weights are never changed by size sampling.
            assert(!memcmp(sample + 8 + i * 52 + 24, s.body + 8 + i * 52 + 24, 28));
            memcpy(positions + i * 3, v, 12);
        }
        if (!s.direct_morph) {
            for (unsigned i = 0; i < s.count; ++i) {
                const SecondarySizeVertex *v = &s.records[i];
                // Evaluate the forward weighted helper transform, then inspect the
                // visible surface rather than its compensated bind-space vertices.
                for (unsigned d = 0; d < 3; ++d) {
                    float *p = &positions[v->vertex * 3 + d];
                    *p = *p * (1 + v->influence * (size - 1)) - v->anchor[d] * (size - 1);
                }
            }
        }
        if (female) {
            float peak = 0;
            double fullness = 0, width = 0;
            for (unsigned i = 0; i < s.vertices; ++i) {
                const float *p = reference + 3 * i, *q = positions + 3 * i;
                assert(fabsf(q[1] - p[1]) < 1e-6f);
                // Conforming around the torso preserves the radial direction,
                // allowing both lateral width and forward depth to change.
                assert(fabsf(q[0] * p[2] - q[2] * p[0]) < 1e-6f);
                if (fabsf(p[0]) < .15f && p[1] > 1.04f && p[1] < 1.235f) {
                    peak = fmaxf(peak, q[2]);
                }
                if (fabsf(p[0]) < .215f && p[1] > .96f && p[1] < 1.285f && p[2] > .08f) {
                    fullness += q[2];
                    width += fabsf(q[0]);
                }
                if (percent > first_percent) {
                    assert(fabsf(q[2] - last[3 * i + 2]) < .004f);
                    assert(fabsf(q[0] - last[3 * i]) < .004f);
                }
                if (p[2] <= 0 || p[1] <= .96f || p[1] >= 1.285f) {
                    assert(fabsf(q[2] - p[2]) < 1e-6f && fabsf(q[0] - p[0]) < 1e-6f);
                }
            }
            assert(peak > previous_peak + 1e-6f);
            previous_peak = peak;
            // Different donor contours may recede locally at the upper chest.
            // Total front fullness must still increase continuously with size.
            assert(fullness > previous_fullness + 1e-5);
            previous_fullness = fullness;
            assert(width > previous_width + 1e-5);
            previous_width = width;
            if (percent == 30) {
                assert(peak > .16f && peak < .18f);
            }
            if (percent == 60) {
                assert(peak > .19f && peak < .23f);
            }
            if (percent == 100) {
                assert(peak > .22f && peak < .27f);
            }
        }
        if (percent == 100) {
            for (unsigned i = 0; i < s.vertices * 3; ++i) {
                assert(fabsf(positions[i] - reference[i]) < 1e-6f);
            }
            if (female) {
                for (unsigned i = 0; i < s.vertices; ++i) {
                    float a[3], b[3];
                    memcpy(a, sample + 8 + 52 * i + 12, 12);
                    memcpy(b, s.body + 8 + 52 * i + 12, 12);
                    assert(dot(a, b) > .9999f);
                }
            }
        }
        if (!female &&
            (percent == 60 || percent == 80 || percent == 100 || percent == 125 || percent == 150)) {
            for (unsigned i = 0; i < s.vertices; ++i) {
                float fitted[3];
                secondary_shape_resize_male_point(size, reference + 3 * i, fitted);
                for (unsigned d = 0; d < 3; ++d) {
                    assert(fabsf(fitted[d] - positions[3 * i + d]) < 3e-5f);
                }
            }
        }
        if (!female) {
            float current[3];
            dimensions(positions, reference, s.vertices, female, current);
            for (unsigned d = 0; d < 3; ++d) {
                assert(current[d] > previous[d] + 1e-6f);
                previous[d] = current[d];
                float ratio = current[d] / baseline[d];
                if (!female) {
                    assert(fabsf(ratio - current[2] / baseline[2]) < .22f);
                }
                if (percent == 60) {
                    assert(ratio > .45f && ratio < (female ? .99f : .85f));
                    endpoint[0][d] = ratio;
                }
                if (percent == 150) {
                    assert(ratio > (female ? 1.04f : 1.3f) && ratio < 1.6f);
                    endpoint[1][d] = ratio;
                }
            }
        }
        for (unsigned i = 0; i < s.indices; i += 3) {
            const unsigned char *index = s.body + 8 + s.vertices * 52 + 4 * i;
            unsigned a = word(index), b = word(index + 4), c = word(index + 8);
            float original[3], resized[3];
            face(reference, a, b, c, original);
            face(positions, a, b, c, resized);
            float area = dot(original, original);
            if (area < 1e-16f) {
                continue;
            }
            if (female) {
                unsigned k = percent <= 60 ? 0 : 1;
                area = fminf(endpoint_area[k * (s.indices / 3) + i / 3],
                             endpoint_area[(k + 1) * (s.indices / 3) + i / 3]);
            }
            float ratio = sqrtf(dot(resized, resized) / area);
            minimum = fminf(minimum, ratio);
            assert(ratio > .20f); // No crushed triangles at the attachment.
            if (!female) {
                assert(dot(original, resized) > 0);
            } else {
                // A rounded donor can rotate a face by >90 degrees between
                // endpoints. Check outward winding around the torso instead.
                float x = (reference[3 * a] + reference[3 * b] + reference[3 * c]) / 3;
                float y = (reference[3 * a + 1] + reference[3 * b + 1] + reference[3 * c + 1]) / 3;
                float z = (reference[3 * a + 2] + reference[3 * b + 2] + reference[3 * c + 2]) / 3;
                float before = original[0] * x + original[2] * z;
                if (fabsf(x) < .2f && z > .08f && y > 1.015f && y < 1.24f && fabsf(before) > 1e-10f) {
                    x = (positions[3 * a] + positions[3 * b] + positions[3 * c]) / 3;
                    z = (positions[3 * a + 2] + positions[3 * b + 2] + positions[3 * c + 2]) / 3;
                    assert(before * (resized[0] * x + resized[2] * z) > 0);
                }
                if (percent > first_percent) {
                    float prior[3];
                    face(last, a, b, c, prior);
                    assert(dot(prior, resized) > 0);
                }
            }
        }
        memcpy(last, positions, s.vertices * 12);
        free(sample);
    }
    // Repeated endpoint edits always start from the immutable authored body.
    unsigned char *first, *again;
    assert(secondary_shape_sample(&s, s.keys[0], &first));
    assert(secondary_shape_sample(&s, s.keys[4], &again));
    free(again);
    assert(secondary_shape_sample(&s, s.keys[0], &again));
    assert(!memcmp(first, again, s.bytes));
    free(first);
    free(again);
    if (female) {
        for (unsigned i = 0; i < s.count; ++i) {
            const SecondarySizeVertex *v = &s.records[i];
            for (unsigned d = 0; d < 3; ++d) {
                assert(fabsf(v->sample[1][d] - .5f * (v->sample[0][d] + v->sample[2][d])) < 1e-6f);
                assert(fabsf(v->sample[3][d] - .5f * (v->sample[2][d] + v->sample[4][d])) < 1e-6f);
            }
        }
    }
    free(last);
    free(endpoint_area);
    free(reference);
    free(positions);
    secondary_shape_release(&s);
    assert(!s.body && !s.records);
    printf("PASS  %s surfaces: all integer percentages, no folds/collapse (min area %.2f), normals and "
           "reset\n",
           female ? "Chest 30/60/100 morph" : "Male 60-150% size", minimum);
    if (female) {
        puts("PASS  Chest targets: direct morph skinning, bounded projection, fixed attachments and "
             "continuous interpolation");
    } else {
        printf("PASS  Male width/height/projection: small %.2f / %.2f / %.2f; large %.2f / %.2f / %.2f\n",
               endpoint[0][0], endpoint[0][1], endpoint[0][2], endpoint[1][0], endpoint[1][1],
               endpoint[1][2]);
    }
}
