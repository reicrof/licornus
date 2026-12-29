#include "../src/animation.h"
#include "../src/face.h"
#include <fieldwork/parts.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    if (argc < 4) {
        return 2;
    }
    if (!strcmp(argv[2], "--face")) {
        return face_valid(argv[1]) ? 0 : 1;
    }
    size_t n;
    void *bytes = lc_read(argv[1], &n);
    fw_alloc_t *a = fw_alloc_create("rig", 256u << 20, 0),
               *scratch = fw_alloc_create("scratch", 512u << 20, 0);
    if (!bytes) {
        fprintf(stderr, "Missing or empty file %s\n", argv[1]);
        return 1;
    }
    if (!strcmp(argv[2], "--props")) {
        const fw_part_colliders_t *parts = NULL;
        unsigned count = 0;
        const char *error = fw_part_decode_colliders(bytes, n, scratch, &parts, &count);
        if (error || !count) {
            fprintf(stderr, "%s: invalid prop library %s (%s)\n", argv[3], argv[1],
                    error ? error : "empty");
        }
        free(bytes);
        fw_alloc_release(scratch);
        fw_alloc_release(a);
        return error || !count;
    }
    const fw_rig_t *rig = NULL;
    const char *err = fw_rig_decode(bytes, n, a, scratch, &rig);
    free(bytes);
    if (err) {
        fprintf(stderr, "humanoid: %s (%s)\n", err, argv[1]);
        return 1;
    }
    fw_motion_t *m = fw_motion_create(rig, a);
    int failed = 0;
    for (int i = 3; i < argc; i++) {
        Clip c;
        char why[256] = "binding failed";
        Binding b;
        if (!clip_load(&c, argv[2], argv[i], argv[i])) {
            failed = 1;
            continue;
        }
        if (!clip_validate(&c, rig, why, sizeof why) || !clip_bind(&b, &c, rig, m) ||
            !clip_sample(&b, c.duration * .5f, (fw_model_instance_t){.scale = 1}, scratch)) {
            fprintf(stderr, "%s / %s / humanoid: %s\n", argv[2], argv[i], why);
            failed = 1;
        }
        free(c.tracks);
        fw_alloc_reset(scratch);
    }
    fw_alloc_release(scratch);
    fw_alloc_release(a);
    return failed;
}
