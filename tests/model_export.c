#include "model_export.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#include <math.h>


static void compare_playback(const ModelFile *file, Clip *clip) {
    fw_alloc_t *assets = fw_alloc_create("motion test assets", 128u << 20, 0);
    fw_alloc_t *scratch = fw_alloc_create("motion test scratch", 64u << 20, 0);
    const fw_rig_t *rig = NULL;
    assert(!fw_rig_decode(file->bytes, file->length, assets, scratch, &rig));
    const fw_motion_t *motion = fw_motion_create(rig, assets);
    Binding binding;
    assert(clip_bind(&binding, clip, rig, motion));
    // Licornus reads the original keys back from the GLB. Exercise that
    // playback path at every sample, including loop and boundary cases.
    Clip restored;
    Binding published;
    assert(humanoid_open(file->path));
    assert(humanoid_load_clip(&restored, clip->name, NULL));
    humanoid_close();
    assert(clip_bind(&published, &restored, rig, motion));
    const fw_animation_clip_t *baked = fw_rig_clip(rig, clip->name);
    assert(baked && baked->frames > 1);
    for (int loop = 0; loop < 2; loop++) {
        for (int step = -1; step <= (int)baked->frames; step++) {
            fw_alloc_reset(scratch);
            float time = clip->duration * step / (baked->frames - 1);
            fw_model_instance_t instance = {.scale = 1};
            fw_pose_t *independent = clip_pose(&binding, time, loop, instance, scratch);
            fw_clip_sample_t sample = {.clip = baked,
                                       .time = fmaxf(0, time), .weight = 1, .loop = loop};
            fw_layers_t *layers = fw_layers_sample(motion, &sample, 1, scratch);
            fw_pose_t *generic = layers ? fw_layers_evaluate(layers, instance, scratch) : NULL;
            fw_pose_t *embedded = clip_pose(&published, time, loop, instance, scratch);
            assert(independent && embedded && generic);
            // Generic glTF bakes SLERP to a 30 Hz grid. The track API uses
            // normalized lerp. They agree at keys and halfway between keys.
            int phase = step < 0 ? 0 : step;
            if (phase >= (int)baked->frames - 1)
                phase = loop ? phase % (baked->frames - 1) : (int)baked->frames - 1;
            bool coincident = (2u * phase * (clip->frames - 1)) % (baked->frames - 1) == 0;
            for (unsigned j = 0; j < fw_rig_joint_count(rig); j++) {
                fw_joint_pose_t a, b;
                assert(fw_pose_joint_world(independent, j, &a) && fw_pose_joint_world(embedded, j, &b));
                float position = fabsf(a.position.x-b.position.x) + fabsf(a.position.y-b.position.y) +
                                 fabsf(a.position.z-b.position.z);
                float dot = 0;
                for (int k = 0; k < 4; k++) dot += a.orientation[k]*b.orientation[k];
                if (position > .0002f || fabsf(fabsf(dot)-1) > .0001f) {
                    fprintf(stderr, "%s joint %u at %g loop %d: position %g orientation %g\n",
                            clip->name, j, time, loop, position, dot);
                    assert(0);
                }
                if (coincident) {
                    assert(fw_pose_joint_world(generic, j, &b));
                    assert(fabsf(a.position.x-b.position.x) + fabsf(a.position.y-b.position.y) +
                           fabsf(a.position.z-b.position.z) <= .0002f);
                    dot = 0;
                    for (int k = 0; k < 4; k++) dot += a.orientation[k]*b.orientation[k];
                    assert(fabsf(fabsf(dot)-1) <= .0001f);
                }
            }
        }
    }
    free(published.tracks);
    free(restored.tracks);
    free(binding.tracks);
    fw_alloc_release(scratch);
    fw_alloc_release(assets);
}

static void translation_guards(const ModelFile *file) {
    char path[1200];
    snprintf(path, sizeof path, "%s.test.clip", file->path);
    const char *bad[] = {
        "1 2\n@translation Hips - 0 1 0 0 2\n",
        "1 1\n@translation Hips - 0 nan 0\n",
        "1 1\n@translation Hips - 0 1 0\n@translation Hips - 0 2 0\n",
        "1 1\nHips - 0 0 0 1\nHips - 0 0 0 1\n",
        "1 1\n@scale Hips - 1 1 1\n"
    };
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) {
        FILE *f = fopen(path, "w");
        assert(f && fputs(bad[i], f) >= 0 && !fclose(f));
        Clip clip;
        assert(!clip_load(&clip, "test", "invalid", path));
        assert(!clip.tracks && !clip.count);
    }
    for (int mixed = 0; mixed < 2; mixed++) {
        FILE *f = fopen(path, "w");
        assert(f);
        fputs("1 2\n@translation Hips - 0 .8 0 .2 1.2 .4\n", f);
        if (mixed) fputs("Hips - 0 0 0 1 0 0 0 1\n", f);
        assert(!fclose(f));
        Clip clip;
        assert(clip_load(&clip, "test", "position", path));
        fw_alloc_t *assets = fw_alloc_create("translation assets", 128u << 20, 0);
        fw_alloc_t *scratch = fw_alloc_create("translation scratch", 64u << 20, 0);
        const fw_rig_t *rig = NULL;
        assert(!fw_rig_decode(file->bytes, file->length, assets, scratch, &rig));
        fw_motion_t *motion = fw_motion_create(rig, assets);
        Binding binding;
        assert(clip_bind(&binding, &clip, rig, motion));
        float times[] = {-.2f, 0, .25f, 1, 1.25f};
        for (int loop = 0; loop < 2; loop++) {
            for (unsigned i = 0; i < sizeof times / sizeof *times; i++) {
                fw_alloc_reset(scratch);
                fw_pose_t *pose = clip_pose(&binding, times[i], loop,
                                           (fw_model_instance_t){.scale = 1}, scratch);
                fw_joint_pose_t hip;
                assert(pose && fw_pose_joint_world(pose, fw_rig_joint(rig, "Hips"), &hip));
                float t = fmaxf(0, times[i]);
                t = loop ? fmodf(t, 1) : fminf(t, 1);
                assert(fabsf(hip.position.x - .2f*t) < .00001f);
                assert(fabsf(hip.position.y - (.8f+.4f*t)) < .00001f);
                assert(fabsf(hip.position.z - .4f*t) < .00001f);
            }
        }
        assert(!clip_pose(&binding, NAN, true, (fw_model_instance_t){.scale = 1}, scratch));
        Binding unbound = binding;
        unbound.tracks = NULL;
        assert(!clip_pose(&unbound, 0, true, (fw_model_instance_t){.scale = 1}, scratch));
        free(binding.tracks);
        free(clip.tracks);
        fw_alloc_release(scratch);
        fw_alloc_release(assets);
    }
    assert(!remove(path));
}

int main(int argc, char **argv) {
    assert(argc >= 4);
    ModelFile f = {0}, stale = {0};
    char msg[256] = {0};
    for (int k = 3; k < argc; k++) {
        assert(model_open(&f, argv[1], argv[2], msg, sizeof msg));
        const char *leaf = strrchr(argv[k], '/');
        char name[48];
        snprintf(name, sizeof name, "%s", leaf ? leaf + 1 : argv[k]);
        *strrchr(name, '.') = 0;
        Clip c;
        assert(clip_load(&c, "test", name, argv[k]));
        assert(!model_contains(&f, name));
        assert(model_open(&stale, argv[1], argv[2], msg, sizeof msg));
        if (!model_merge(&f, &c, name, msg, sizeof msg)) {
            fprintf(stderr, "%s\n", msg);
            return 1;
        }
        assert(model_contains(&f, name) && f.count == k - 2);
        puts(msg);
        compare_playback(&f, &c);
        assert(!model_merge(&stale, &c, name, msg, sizeof msg));
        assert(strstr(msg, "changed on disk"));
        assert(!model_merge(&f, &c, name, msg, sizeof msg));
        if (k == argc - 1) {
            strcpy(c.tracks[0].parent, "Wrong");
            assert(!model_merge(&f, &c, "invalid", msg, sizeof msg));
            assert(strstr(msg, "parent"));
        }
        free(c.tracks);
    }
    assert(humanoid_open(f.path));
    for (int k = 3; k < argc; ++k) {
        const Clip *baked = humanoid_clip_at(k - 3);
        Clip source;
        assert(baked && clip_load(&source, "original", baked->name, argv[k]));
        assert(baked->frames == source.frames && baked->duration == source.duration &&
               baked->count == source.count);
        for (unsigned i = 0; i < source.count; ++i) {
            const Track *a = source.tracks + i, *b = baked->tracks + i;
            assert(!strcmp(a->name, b->name) && !strcmp(a->parent, b->parent) &&
                   a->translation == b->translation);
            for (unsigned j = 0; j < source.frames; ++j) {
                for (int p = 0; p < 4; ++p) {
                    assert(fabsf(a->q[j][p] - b->q[j][p]) < .0001f);
                }
            }
        }
        free(source.tracks);
    }
    humanoid_close();
    translation_guards(&f);
    model_close(&stale);
    model_close(&f);
    return 0;
}
