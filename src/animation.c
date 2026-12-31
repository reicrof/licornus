#include "asset_file.h"
#include "animation.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
void *lc_read(const char *path, size_t *size) {
    *size = 0;
    FILE *f = fopen(LC_FILE(path), "rb");
    if (!f) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END)) {
        fclose(f);
        return NULL;
    }
    long n = ftell(f);
    rewind(f);
    char *data = n > 0 && n < 128 * 1024 * 1024 ? malloc(n + 1) : NULL;
    if (data && fread(data, 1, n, f) == (size_t)n) {
        *size = n;
        data[n] = 0;
    } else {
        free(data);
        data = NULL;
    }
    fclose(f);
    return data;
}
bool clip_load(Clip *c, const char *owner, const char *name, const char *path) {
    *c = (Clip){0};
    snprintf(c->name, sizeof c->name, "%s", name);
    snprintf(c->owner, sizeof c->owner, "%s", owner);
    FILE *f = fopen(LC_FILE(path), "r");
    if (!f) {
        goto fail;
    }
    if (fscanf(f, "%f%u", &c->duration, &c->frames) != 2 || !isfinite(c->duration) || c->duration <= 0 ||
        !c->frames || c->frames > SAMPLES) {
        goto fail;
    }
    int got;
    for (;;) {
        Track track = {0};
        got = fscanf(f, "%63s", track.name);
        if (got == EOF && !ferror(f)) {
            break;
        }
        if (got != 1 || c->count == JOINTS) {
            goto fail;
        }
        if (!strcmp(track.name, "@translation")) {
            track.translation = true;
            if (fscanf(f, "%63s", track.name) != 1) {
                goto fail;
            }
        }
        if (track.name[0] == '@' || fscanf(f, "%63s", track.parent) != 1) {
            goto fail;
        }
        for (unsigned i = 0; i < c->count; i++) {
            if (track.translation == c->tracks[i].translation && !strcmp(track.name, c->tracks[i].name)) {
                goto fail;
            }
        }
        for (unsigned j = 0; j < c->frames; j++) {
            float len = 0;
            for (int a = 0; a < (track.translation ? 3 : 4); a++) {
                float *v = track.q[j] + a;
                if (fscanf(f, "%f", v) != 1 || !isfinite(*v)) {
                    goto fail;
                }
                len += *v * *v;
            }
            if (!track.translation && fabsf(1 - len) > .01f) {
                goto fail;
            }
        }
        Track *t = realloc(c->tracks, (1 + c->count) * sizeof *t);
        if (!t) {
            goto fail;
        }
        c->tracks = t;
        t[c->count++] = track;
    }
    if (!c->count) {
        goto fail;
    }
    fclose(f);
    return true;
fail:
    if (f) {
        fclose(f);
    }
    free(c->tracks);
    c->tracks = NULL;
    c->count = 0;
    c->warned = true;
    fprintf(stderr, "%s / %s / humanoid: missing or malformed animation %s\n", owner, name, path);
    return false;
}
// One structural check, called by the build tool and dynamic package activation.
bool clip_validate(const Clip *c, const fw_rig_t *rig, char *why, size_t n) {
    if (!rig || !c || !c->count) {
        snprintf(why, n, "missing clip or rig");
        return false;
    }
    for (unsigned i = 0; i < c->count; i++) {
        Track *t = &c->tracks[i];
        int j = fw_rig_joint(rig, t->name);
        if (j < 0) {
            snprintf(why, n, "missing bone %s", t->name);
            return false;
        }
        int p = fw_rig_parent(rig, j);
        const char *actual = p < 0 ? "-" : fw_rig_joint_name(rig, p);
        if (strcmp(actual, t->parent)) {
            snprintf(why, n, "bone %s requires parent %s, found %s", t->name, t->parent, actual);
            return false;
        }
    }
    return true;
}
bool clip_bind(Binding *b, Clip *c, const fw_rig_t *rig, const fw_motion_t *motion) {
    if (!b) {
        return false;
    }
    *b = (Binding){0};
    if (!c || !c->tracks || !rig || !motion) {
        return false;
    }
    if (!c->count || c->count > JOINTS || !c->frames || c->frames > SAMPLES) {
        return false;
    }
    fw_rotation_track_t *tracks = calloc(c->count, sizeof *tracks);
    if (!tracks) {
        return false;
    }
    unsigned rotations = 0, positions = 0;
    for (unsigned i = 0; i < c->count; i++) {
        const Track *t = c->tracks + i;
        int joint = fw_rig_joint(rig, t->name);
        bool ok = joint >= 0;
        if (ok && t->translation) {
            tracks[c->count - 1 - positions++] = (fw_rotation_track_t){
                .rig = rig, .keys = t->q, .joint = (unsigned)joint, .frames = c->frames};
        } else if (ok) {
            ok = fw_rotation_track_bind(&tracks[rotations++], rig, t->name, t->q, c->frames);
        }
        if (!ok) {
            if (!c->warned) {
                fprintf(stderr, "%s / %s / humanoid: missing bone %s\n", c->owner, c->name, t->name);
            }
            c->warned = true;
            free(tracks);
            return false;
        }
    }
    b->tracks = tracks;
    b->rotations = rotations;
    b->clip = c;
    b->rig = rig;
    b->motion = motion;
    return true;
}
static fw_layers_t *local_layers(const Binding *b, float time, bool loop, fw_alloc_t *scratch) {
    if (!b || !b->clip || !b->clip->count || !b->clip->frames || !b->clip->tracks || !b->rig ||
        !b->motion || !b->tracks || !isfinite(time) || !scratch) {
        return NULL;
    }
    const Clip *c = b->clip;
    fw_clip_sample_t rest = {.clip = fw_rig_clip_at(b->rig, 0), .weight = 1};
    if (b->rotations > c->count || !isfinite(c->duration) || c->duration <= 0) {
        return NULL;
    }
    fw_layers_t *l = b->rotations
        ? fw_layers_sample_rotations(b->motion, rest, b->tracks, b->rotations,
                                    c->duration, time, loop, scratch)
        : fw_layers_sample(b->motion, &rest, 1, scratch);
    if (!l) {
        return NULL;
    }
    float seconds = fmaxf(0, time);
    double phase = (loop ? fmodf(seconds, c->duration) : fminf(seconds, c->duration)) / (double)c->duration;
    double frame = phase * (c->frames - 1);
    unsigned first = (unsigned)frame, next = first + 1 < c->frames ? first + 1 : first;
    float mix = frame - first;
    for (unsigned i = b->rotations; i < c->count; i++) {
        const fw_rotation_track_t *t = b->tracks + i;
        fw_joint_pose_t local;
        if (t->rig != b->rig || !t->keys || t->frames != c->frames ||
            !fw_layers_joint(l, t->joint, &local)) {
            return NULL;
        }
        const float *a = t->keys[first], *z = t->keys[next];
        local.position = (fw_vec3_t){a[0] + (z[0] - a[0]) * mix,
                                    a[1] + (z[1] - a[1]) * mix,
                                    a[2] + (z[2] - a[2]) * mix};
        if (!fw_layers_edit(l, t->joint, local, 1)) {
            return NULL;
        }
    }
    return l;
}
fw_pose_t *clip_pose(const Binding *b, float time, bool loop, fw_model_instance_t instance,
                     fw_alloc_t *scratch) {
    fw_layers_t *l = local_layers(b, time, loop, scratch);
    return l ? fw_layers_evaluate(l, instance, scratch) : NULL;
}

fw_pose_t *upper_pose(const Binding *base, float time, const Binding *action, float offset, float weight,
                      fw_model_instance_t instance, fw_alloc_t *scratch) {
    if (!base || !action || !base->rig || base->rig != action->rig) {
        return NULL;
    }
    const fw_rig_t *rig = base->rig;
    int root = fw_rig_joint(rig, "Spine");
    if (root < 0) {
        return NULL;
    }
    fw_layers_t *lower = local_layers(base, time, true, scratch);
    fw_layers_t *upper = local_layers(action, offset, false, scratch);
    if (!lower || !upper) {
        return NULL;
    }
    for (unsigned i = 0; i < action->rotations; i++) {
        int joint = action->tracks[i].joint;
        int ancestor = joint;
        while (ancestor >= 0 && ancestor != root) {
            ancestor = fw_rig_parent(rig, ancestor);
        }
        if (ancestor != root) {
            continue;
        }
        fw_joint_pose_t pose;
        if (!fw_layers_joint(upper, joint, &pose) || !fw_layers_edit(lower, joint, pose, weight)) {
            return NULL;
        }
    }
    return fw_layers_evaluate(lower, instance, scratch);
}
const fw_skin_pose_t *clip_sample(const Binding *b, float time, fw_model_instance_t instance,
                                  fw_alloc_t *scratch) {
    fw_pose_t *p = clip_pose(b, time, true, instance, scratch);
    return p ? fw_pose_finish(p, scratch) : NULL;
}
