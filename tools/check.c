#include "../src/animation.h"
#include "../src/manifest.h"
#include "../src/face.h"
#include "../src/decals.h"
#include <fieldwork/parts.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--contract")) {
        printf("{\"runtime\":%u,\"runtimeBytes\":%zu,\"roundBytes\":%zu,\"sceneBytes\":%zu}\n",
               (unsigned)LC_RUNTIME_VERSION, sizeof(LcRuntime), sizeof(LcRound), sizeof(LcScene));
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--runtime-version")) {
        printf("%u\n", (unsigned)LC_RUNTIME_VERSION);
        return 0;
    }
    if (argc < 4) {
        return 2;
    }
    if (!strcmp(argv[2], "--audio")) {
        return valid_audio(argv[1]) ? 0 : 1;
    }
    bool resolve = !strcmp(argv[2], "--resolve");
    bool files = argc == 5 && !strcmp(argv[2], "--files");
    if (files || resolve || !strcmp(argv[2], "--manifest")) {
        Manifest m;
        char error[240];
        if (manifest_read(&m, argv[1], argv[3], !files && argc > 4 ? argv[4] : NULL, error, sizeof error)) {
            if (files) {
                for (unsigned k = 0; k < m.assets; k++) {
                    Asset a = resolve_asset(m.ids[k], argv[4], k < m.required);
                    printf("%c%s\t%c\t%s\n", a.required ? '+' : '?', m.ids[k], a.local ? 'L' : 'S', a.file);
                }
            } else if (resolve) {
                for (unsigned k = 0; k < m.assets; k++) {
                    printf("%c%s\n", k < m.required ? '+' : '?', m.ids[k]);
                }
            }
            return 0;
        }
        fprintf(stderr, "%s: %s\n", argv[1], error);
        return 1;
    }
    if (!strcmp(argv[2], "--decals")) {
        Decals d;
        return decals_read(&d, argv[1]) ? 0 : 1;
    }
    if (!strcmp(argv[2], "--logos") || !strcmp(argv[2], "--blood")) {
        SDL_Surface *png = SDL_LoadPNG(argv[1]);
        bool valid = png && png->w == 512 && png->h == (!strcmp(argv[2], "--blood") ? 512 : 384);
        SDL_DestroySurface(png);
        return valid ? 0 : 1;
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
    if (!strcmp(argv[2], "--props") || !strcmp(argv[2], "--parts")) {
        const fw_part_colliders_t *parts = NULL;
        unsigned count = 0;
        const char *error = fw_part_decode_colliders(bytes, n, scratch, &parts, &count);
        if (error || !count) {
            fprintf(stderr, "%s: invalid prop library %s (%s)\n", argv[3], argv[1],
                    error ? error : "empty");
        }
        if (!error && count && !strcmp(argv[2], "--parts")) {
            for (unsigned i = 0; i < count; i++) {
                const fw_part_colliders_t *p = parts + i;
                if (strpbrk(p->name, "\n\t\r")) {
                    return 1;
                }
                printf("%s\t%.9g %.9g %.9g %.9g %.9g %.9g\n", p->name, p->min.x, p->min.y, p->min.z,
                       p->max.x, p->max.y, p->max.z);
            }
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
