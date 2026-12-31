// Generated from the same target declarations as the actual game module.
#define LC_VERIFY_SNAPSHOT
#include "game_snapshot.c"
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    uint64_t checksum;
    size_t bytes;
} Sample;

static bool put(void *context, const void *data, size_t size) {
    Sample *s = context;
    const uint8_t *p = data;
    for (size_t i = 0; i < size; ++i)
        s->checksum = (s->checksum ^ p[i]) * UINT64_C(1099511628211);
    s->bytes += size;
    return true;
}

static uint64_t encode(const LcTestState *state) {
    Sample s = {UINT64_C(14695981039346656037), 0};
    size_t expected = test_snapshot(NULL, NULL, NULL);
    if (expected <= 8 || test_snapshot(state, put, &s) != expected || s.bytes != expected)
        abort();
    return s.checksum;
}

static bool reject(void *ctx, const void *data, size_t size) {
    (void)ctx;
    (void)data;
    (void)size;
    return false;
}

int main(void) {
    LcTestState *state = calloc(1, sizeof *state), *before = malloc(sizeof *before);
    if (!state || !before) return 2;
    uint64_t baseline = encode(state);
    unsigned fields = 0;
#define CHECK_FIELD(field) do { \
    state->field = 1; \
    memcpy(before, state, sizeof *state); \
    if (encode(state) == baseline || memcmp(before, state, sizeof *state)) { \
        fprintf(stderr, "Missing or mutated field %s\n", #field); \
        return 1; \
    } \
    state->field = 0; \
    ++fields; \
} while (0)
#include "snapshot_fields.inc"
#undef CHECK_FIELD
    if (test_snapshot(state, reject, NULL) || fields == 0) return 1;
    printf("PASS %s snapshot, %zu bytes, %u scalar and array checks, read-only\n",
           LC_TEST_GAME, test_snapshot(NULL, NULL, NULL), fields);
    free(before);
    free(state);
    return 0;
}
