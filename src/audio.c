#include "asset_file.h"
#include "host.h"
enum { SFX_BUS, MUSIC_BUS, VOICE_BUS, TRACK_BUS, LOCAL_BUSES = TRACK_BUS + LC_AUDIO_TRACKS };
void audio_change(App *a) {
    if (a->localAudio) {
        float gain = a->profile.effects * .1f;
        fw_audio_bus_gain(a->localAudio, SFX_BUS, gain * (a->speech ? .58f : 1));
        fw_audio_bus_gain(a->localAudio, VOICE_BUS, gain);
        fw_audio_bus_gain(a->localAudio, MUSIC_BUS, a->profile.music * .1f);
        for (unsigned k = 0; k < LC_AUDIO_TRACKS; ++k) {
            fw_audio_bus_gain(
                a->localAudio, TRACK_BUS + k,
                (a->trackPlan[k].kind == LC_AUDIO_MUSIC ? a->profile.music : a->profile.effects) * .1f);
        }
    }
    if (a->audio) {
        fw_audio_bus_gain(a->audio, 0, a->profile.music * .1f);
        fw_audio_bus_gain(a->audio, 1, a->profile.effects * .1f);
    }
}
void play_feedback(App *a, const fw_audio_clip_t *sound) {
    if (sound && a->audio) {
        fw_audio_play(a->audio, 1, sound, .72f, false);
    }
}
static int effect_slot(App *a, const char *id) {
    Item *i = current(a);
    for (int k = 0; k < i->effectCount; k++) {
        if (!strcmp(id, i->effects[k].name)) {
            return k;
        }
    }
    return -1;
}
static const fw_audio_clip_t *ready_effect(App *a, int slot) {
    return slot >= 0 && a->audioAssets[slot].state == LC_LOAD_READY ? a->effects[slot] : NULL;
}
static void play_cue(App *a, const fw_audio_clip_t *clip, unsigned kind) {
    if (!clip) {
        return;
    }
    if (kind == LC_EFFECT) {
        fw_audio_play(a->localAudio, SFX_BUS, clip, .86f, false);
        return;
    }
    if (a->speech && fw_audio_playing(a->localAudio, a->speech)) {
        if (kind == LC_VOICE) {
            return;
        }
        fw_audio_stop(a->localAudio, a->speech);
    }
    a->speech = fw_audio_play(a->localAudio, VOICE_BUS, clip, 1, false);
    audio_change(a);
}
// Failed assets cannot recover until a resource retry, which clears this queue.
// Reclaim their slots before admission as well as ticking: loading can publish a
// failure after tick_cues and before a scene submits its next batch.
static void prune_failed_cues(App *a) {
    unsigned left = 0;
    for (unsigned k = 0; k < a->pendingCount; ++k) {
        if (a->audioAssets[a->pending[k].slot].state != LC_LOAD_FAILED) {
            a->pending[left++] = a->pending[k];
        }
    }
    a->pendingCount = left;
}
// Resolve names while the emitting package is current. Never resubmit a replay frame.
void submit_cues(App *a) {
    audio_submit(a);
    prune_failed_cues(a);
    LcCues *out = &a->scene.audio;
    for (unsigned k = 0; k < out->count && k < LC_CUES; k++) {
        LcCue *cue = &out->cues[k];
        cue->id[sizeof cue->id - 1] = 0;
        int slot = effect_slot(a, cue->id);
        if (slot < 0 || a->audioAssets[slot].state == LC_LOAD_FAILED || cue->kind > LC_ANNOUNCEMENT ||
            !(cue->delay >= 0 && cue->delay <= 10)) {
            continue;
        }
        unsigned ticks = (unsigned)lroundf(cue->delay * RATE);
        if (!ticks) {
            play_cue(a, ready_effect(a, slot), cue->kind);
        } else if (a->pendingCount < sizeof a->pending / sizeof *a->pending) {
            unsigned j = a->pendingCount++;
            a->pending[j].slot = slot;
            a->pending[j].kind = cue->kind;
            a->pending[j].ticks = ticks;
        }
    }
    out->count = 0;
}
void tick_cues(App *a) {
    prune_failed_cues(a);
    if (a->speech && !fw_audio_playing(a->localAudio, a->speech)) {
        a->speech = 0;
        audio_change(a);
    }
    unsigned left = 0;
    for (unsigned k = 0; k < a->pendingCount; k++) {
        if (--a->pending[k].ticks == 0) {
            play_cue(a, ready_effect(a, a->pending[k].slot), a->pending[k].kind);
        } else {
            a->pending[left++] = a->pending[k];
        }
    }
    a->pendingCount = left;
}
void clear_cues(App *a) {
    memset(a->loop, 0, sizeof a->loop);
    a->pendingCount = 0;
    a->speech = 0;
    if (a->localAudio) {
        fw_audio_stop_bus(a->localAudio, SFX_BUS);
        fw_audio_stop_bus(a->localAudio, VOICE_BUS);
        audio_change(a);
    }
}
void stop_local(App *a) {
    clear_cues(a);
    audio_stop_tracks(a);
    if (a->localAudio) {
        fw_audio_close(a->localAudio);
    }
    memset(a->effects, 0, sizeof a->effects);
    memset(a->audioAssets, 0, sizeof a->audioAssets);
    a->audioLoadIndex = 0;
    a->audioLoadFailed = false;
    memset(a->tracks, 0, sizeof a->tracks);
    a->musicSlot = a->loadedTracks = a->loadingTrack = 0;
    a->localAudio = NULL;
    a->spatialAudio = false;
    a->localSound = a->localMusic = NULL;
    if (a->audio && a->song) {
        fw_audio_voice_gain(a->audio, a->song, .24f, 300);
    }
}
void pause_audio(App *a, bool pause) { fw_audio_pause(a->localAudio, pause); }
static LcLoadState resource_state(App *a) {
    if (a->audioLoadFailed) {
        return LC_LOAD_FAILED;
    }
    Item *i = current(a);
    for (int k = 0; k < i->effectCount; ++k) {
        if (i->effects[k].required && a->audioAssets[k].state != LC_LOAD_READY) {
            return a->audioAssets[k].state;
        }
    }
    return LC_LOAD_READY;
}
static void music_path(char *path, size_t capacity, const Item *i, unsigned slot) {
    char name[24] = "music.ogg";
    if (slot) {
        snprintf(name, sizeof name, "music%u.ogg", slot);
    }
    snprintf(path, capacity, "%s/assets/audio/%s", i->dir, name);
    SDL_PathInfo info;
    if (*i->collection && !SDL_GetPathInfo(LC_FILE(path), &info)) {
        snprintf(path, capacity, "assets/collections/%s/audio/%s", i->collection, name);
    }
}
void start_audio(App *a, Item *i) {
    stop_local(a);
    a->audioFrame = (LcAudioFrame){0};
    for (int k = 0; k < i->effectCount; ++k) {
        SET(a->audioAssets[k].id, "%s", i->effects[k].name);
        a->audioAssets[k].state = LC_LOAD_PENDING;
    }
    if (a->audio) {
        unsigned budget[LOCAL_BUSES] = {16, 1, 1};
        for (unsigned k = TRACK_BUS; k < LOCAL_BUSES; ++k) {
            budget[k] = 1;
        }
        a->localAudio = fw_audio_open(budget, LOCAL_BUSES);
        if (!a->localAudio) {
            a->audioLoadFailed = true;
            report(a, NULL, "Cannot open game audio: %.140s", fw_audio_error());
        }
    } else {
        // Rendererless/headless sessions have a deterministic virtual transport.
        for (int k = 0; k < i->effectCount; ++k) {
            a->audioAssets[k].state = LC_LOAD_READY;
        }
        a->audioLoadIndex = i->effectCount + 2;
    }
    a->prep.context.resources = resource_state(a);
    audio_change(a); // Apply user volumes before any asynchronously loaded sound can play.
}
static bool managed_music(const App *a) {
    for (unsigned n = 0; n < LC_AUDIO_TRACKS; ++n) {
        if (a->trackPlan[n].action == LC_AUDIO_PLAY && a->trackPlan[n].kind == LC_AUDIO_MUSIC) {
            return true;
        }
    }
    return false;
}
/* One worker-owned decode at a time; never decode a required clip in a UI tick.
 * Optional legacy music/action are prepared through the same queue. */
static bool load_audio(App *a) {
    Item *i = current(a);
    if (a->audioLoadFailed || a->audioLoadIndex >= i->effectCount + 2) {
        return false;
    }
    bool changed = false;
    while (a->audioLoadIndex < i->effectCount + 2) {
        int k = a->audioLoadIndex;
        const fw_audio_clip_t **clip = k < i->effectCount    ? &a->effects[k]
                                       : k == i->effectCount ? &a->localSound
                                                             : &a->localMusic;
        if (!*clip) {
            char path[768];
            if (k < i->effectCount) {
                asset_path(path, sizeof path, &i->effects[k], i->dir);
            } else if (k == i->effectCount) {
                SET(path, "%s/assets/audio/action.wav", i->dir);
            } else {
                music_path(path, sizeof path, i, 0);
            }
            SDL_PathInfo info;
            if (k >= i->effectCount && !SDL_GetPathInfo(LC_FILE(path), &info)) {
                ++a->audioLoadIndex;
                changed = true;
                continue;
            }
            *clip = fw_audio_load_async(a->localAudio, path);
            if (*clip) {
                return changed;
            }
        }
        fw_audio_load_state_t state = fw_audio_clip_status(*clip);
        if (state == FW_AUDIO_LOADING) {
            return changed;
        }
        if (k < i->effectCount) {
            a->audioAssets[k].state = state == FW_AUDIO_READY ? LC_LOAD_READY : LC_LOAD_FAILED;
            a->audioAssets[k].duration = fw_audio_clip_duration(*clip);
        }
        if (state == FW_AUDIO_FAILED) {
            *clip = NULL;
            if (k < i->effectCount && i->effects[k].required) {
                a->audioLoadFailed = true;
                report(a, NULL, "Cannot load sound %.48s. Start to retry.", i->effects[k].name);
                return true;
            }
        } else if (k == i->effectCount + 1) {
            if (!managed_music(a) && !a->musicSlot) {
                if (a->audio && a->song) {
                    fw_audio_voice_gain(a->audio, a->song, 0, 300);
                }
                fw_audio_play(a->localAudio, MUSIC_BUS, a->localMusic, .27f, true);
            }
        }
        ++a->audioLoadIndex;
        changed = true;
    }
    return changed;
}

bool audio_prepare(App *a) {
    LcLoadState previous = a->prep.context.resources;
    bool changed = load_audio(a);
    a->prep.context.resources = resource_state(a);
    return changed || previous != a->prep.context.resources;
}

// Additional music slots are optional like music.ogg. Decode each at most once,
// on first use. A rewound round reselects its track on the next live tick.
static void select_track(App *a, unsigned slot) {
    if (!a->localAudio || slot > LC_MUSIC_SILENT || managed_music(a)) {
        return;
    }
    // A mixer allows one pending decode. Finish publishing the previous
    // request even if rewind or a phase change selected another song.
    if (a->loadingTrack && fw_audio_clip_status(a->tracks[a->loadingTrack - 1]) != FW_AUDIO_LOADING) {
        a->loadingTrack = 0;
    }
    if (slot == a->musicSlot) {
        return;
    }
    const fw_audio_clip_t *clip = a->localMusic;
    if (slot == LC_MUSIC_SILENT) {
        clip = NULL;
    } else if (slot) {
        if (!(a->loadedTracks & (1u << slot))) {
            if (a->loadingTrack || a->audioLoadIndex < current(a)->effectCount + 2) {
                return;
            }
            a->loadedTracks |= 1u << slot;
            char path[650];
            SDL_PathInfo stat;
            music_path(path, sizeof path, current(a), slot);
            if (SDL_GetPathInfo(LC_FILE(path), &stat)) {
                a->tracks[slot - 1] = fw_audio_load_async(a->localAudio, path);
                if (a->tracks[slot - 1]) {
                    a->loadingTrack = slot;
                }
            }
            return;
        }
        clip = a->tracks[slot - 1];
        if (fw_audio_clip_status(clip) != FW_AUDIO_READY) {
            return;
        }
    }
    a->musicSlot = slot;
    fw_audio_stop_bus(a->localAudio, MUSIC_BUS);
    fw_audio_voice_gain(a->audio, a->song, clip || slot == LC_MUSIC_SILENT ? 0 : .24f, 300);
    if (clip) {
        fw_audio_play(a->localAudio, MUSIC_BUS, clip, .27f, true);
    }
}
static void release_slot(App *a, unsigned j) {
    if (a->loop[j].voice) {
        fw_audio_fade_stop(a->localAudio, a->loop[j].voice, 45);
        a->loop[j].voice = 0;
    }
}
void release_loops(App *a) {
    for (unsigned j = 0; j < LC_PLAYERS; j++) {
        release_slot(a, j);
    }
}
static void update_loops(App *a, bool ready) {
    LcRound *r = &a->round;
    for (unsigned j = 0; j < LC_PLAYERS; j++) {
        if (!ready || r->winner != -1 || !(r->loops & (1u << j))) {
            release_slot(a, j);
            continue;
        }
        LcLoop *v = r->loop + j;
        v->id[sizeof v->id - 1] = 0;
        int k = effect_slot(a, v->id);
        if (!ready_effect(a, k) || !(lc_vlength(lc_vsub(a->scene.eye, v->at)) < v->farDistance)) {
            release_slot(a, j);
            continue;
        }
        fw_vec3_t p = fw_vec3(v->at.x, v->at.y, v->at.z);
        fw_audio_playback_t id = a->loop[j].voice;
        if (id && a->loop[j].clip == k && a->loop[j].nearDistance == v->nearDistance &&
            a->loop[j].farDistance == v->farDistance && fw_audio_position(a->localAudio, id, p)) {
            fw_audio_voice_pitch(a->localAudio, id, v->pitch, 45);
            fw_audio_voice_gain(a->localAudio, id, v->gain, 45);
            continue;
        }
        release_slot(a, j);
        a->loop[j].clip = k;
        a->loop[j].nearDistance = v->nearDistance;
        a->loop[j].farDistance = v->farDistance;
        a->loop[j].voice = fw_audio_play_at(a->localAudio, SFX_BUS, a->effects[k],
                                            (fw_audio_source_t){.position = p,
                                                                .min_distance = v->nearDistance,
                                                                .max_distance = v->farDistance,
                                                                .loop = true,
                                                                .gain = v->gain,
                                                                .pitch = v->pitch});
    }
}
static void spatial_sounds(App *a) {
    LcRound *r = &a->round;
    if (!a->localAudio || (!r->sources && !r->loops && !a->spatialAudio)) {
        return;
    }
    if (!a->spatialAudio) {
        fw_audio_spatial_config_t config = {.mode = FW_AUDIO_STEREO};
        a->spatialAudio = fw_audio_configure_spatial(a->localAudio, &config);
    }
    const LcScene *s = &a->scene;
    LcVec dir = lc_aim(s->yaw, s->pitch), at = s->eye;
    bool ready = a->spatialAudio && fw_audio_listener(a->localAudio, fw_vec3(at.x, at.y, at.z),
                                                      fw_vec3(dir.x, dir.y, dir.z), fw_vec3(0, 1, 0));
    update_loops(a, ready);
    for (unsigned j = 0; j < r->sources && j < ARRAY(r->soundAt); j++) {
        r->soundAt[j].id[sizeof r->soundAt[j].id - 1] = 0;
        int k = effect_slot(a, r->soundAt[j].id);
        if (!ready_effect(a, k)) {
            continue;
        }
        LcVec p = r->soundAt[j].at;
        float farDistance = r->soundAt[j].farDistance;
        if (!(lc_vlength(lc_vsub(at, p)) < farDistance)) {
            continue;
        }
        if (ready) {
            fw_audio_play_at(a->localAudio, SFX_BUS, a->effects[k],
                             (fw_audio_source_t){.position = fw_vec3(p.x, p.y, p.z),
                                                 .gain = .86f,
                                                 .min_distance = r->soundAt[j].nearDistance,
                                                 .max_distance = farDistance});
        } else {
            play_cue(a, a->effects[k], LC_EFFECT);
        }
    }
}
void round_sounds(App *a) {
    spatial_sounds(a);
    select_track(a, a->round.music);
    LcRound *r = &a->round;
    r->sound[sizeof r->sound - 1] = 0;
    for (char *id = r->sound; id && *id;) {
        char *next = strchr(id, ',');
        if (next) {
            *next++ = 0;
        }
        int slot = effect_slot(a, id);
        const fw_audio_clip_t *effect = ready_effect(a, slot);
        if (effect || a->localSound) {
            play_cue(a, effect ? effect : a->localSound, LC_EFFECT);
        } else if (!strcmp(id, "tap")) {
            play_feedback(a, a->tap);
        }
        id = next;
    }
}

void audio_stop_tracks(App *a) {
    for (unsigned k = 0; k < LC_AUDIO_TRACKS; ++k) {
        fw_audio_stop(a->localAudio, a->trackVoice[k]);
        a->trackVoice[k] = 0;
        a->trackPlan[k] = (LcAudioCommand){0};
        a->trackFinished[k] = false;
        a->audioFrame.tracks[k] = (LcAudioPlayhead){0};
    }
    a->round.audio = a->audioFrame;
    a->prep.context.round_info.audio = a->audioFrame;
}
static bool valid_track(const LcAudioCommand *c) {
    return c->action == LC_AUDIO_PLAY && (unsigned)c->kind <= LC_AUDIO_EFFECT && c->id[0] &&
           memchr(c->id, 0, sizeof c->id) && isfinite(c->start) && c->start >= 0 && c->start < 1e9 &&
           isfinite(c->offset) && c->offset >= 0 && c->offset < 1e9 && c->gain >= 0 && c->gain <= 1 &&
           c->rate >= .25f && c->rate <= 4;
}
void audio_reconcile(App *a, unsigned seek_mask) {
    // These buses share an origin and are always paused/resumed together.
    // Read once: a callback between slots must not move their common deadline.
    double mixer_clock = fw_audio_clock(a->localAudio, TRACK_BUS);
    for (unsigned k = 0; k < LC_AUDIO_TRACKS; ++k) {
        LcAudioCommand *c = &a->trackPlan[k];
        LcAudioPlayhead *out = &a->audioFrame.tracks[k];
        double previous_duration = out->duration;
        *out = (LcAudioPlayhead){0};
        if (c->action != LC_AUDIO_PLAY) {
            continue;
        }
        int slot = effect_slot(a, c->id);
        if (slot < 0) {
            continue;
        }
        const fw_audio_clip_t *clip = ready_effect(a, slot);
        double delay = fmax(0, c->start - a->audioFrame.clock);
        fw_audio_playhead_t head;
        bool active = fw_audio_playhead(a->localAudio, a->trackVoice[k], &head);
        // A mixer may finish before the next fixed tick. Keep that completion
        // and its duration even if a development reload has replaced the clip.
        bool finished = a->trackFinished[k] || (!active && a->trackVoice[k] && !c->loop);
        if (active && (fabs(head.delay - delay) > .02 ||
                       ((seek_mask & (1u << k)) && (head.delay > 0 || delay > 0)))) {
            fw_audio_stop(a->localAudio, a->trackVoice[k]);
            a->trackVoice[k] = 0;
            active = false;
        }
        double duration = active     ? head.duration
                          : finished ? previous_duration
                          : clip     ? fw_audio_clip_duration(clip)
                                     : a->audioAssets[slot].duration;
        double target = c->offset + fmax(0, a->audioFrame.clock - c->start) * c->rate;
        bool ended = finished || (!c->loop && duration > 0 && target >= duration);
        if (c->loop && duration > 0) {
            target = fmod(target, duration);
        }
        *out = (LcAudioPlayhead){.position = ended ? duration : target,
                                 .duration = duration,
                                 .delay = delay,
                                 .available = clip != NULL,
                                 .playing = !ended};
        if (ended) {
            a->trackFinished[k] = true;
            fw_audio_stop(a->localAudio, a->trackVoice[k]);
            a->trackVoice[k] = 0;
            continue;
        }
        if (active) {
            double error = target - head.position;
            if (c->loop && duration > 0) {
                error -= round(error / duration) * duration;
            }
            if ((seek_mask & (1u << k)) || fabs(error) > .15) {
                fw_audio_seek(a->localAudio, a->trackVoice[k], target);
                fw_audio_voice_pitch(a->localAudio, a->trackVoice[k], c->rate, 0);
            } else {
                float correction = delay ? 0 : (float)fmax(-.003, fmin(.003, error * .02));
                float rate = fmaxf(.25f, fminf(4, c->rate * (1 + correction)));
                fw_audio_voice_pitch(a->localAudio, a->trackVoice[k], rate, 0);
            }
            fw_audio_voice_gain(a->localAudio, a->trackVoice[k], c->gain, 0);
        } else if (clip) {
            // Publish offset and rate atomically. Do not seek a new voice back
            // over the engine's catch-up if the callback has passed the deadline.
            a->trackVoice[k] = fw_audio_play_scheduled(a->localAudio, TRACK_BUS + k, clip,
                (fw_audio_schedule_t){.gain = c->gain, .pitch = c->rate, .loop = c->loop,
                                      .start = mixer_clock + delay, .offset = target});
        }
        if (fw_audio_playhead(a->localAudio, a->trackVoice[k], &head)) {
            out->position = head.position;
            out->duration = head.duration;
            out->delay = head.delay;
        } else if (clip) {
            out->playing = false;
        }
    }
    a->round.audio = a->audioFrame;
    a->prep.context.round_info.audio = a->audioFrame;
}
void audio_tick(App *a) {
    if (a->screen != HOW) {
        audio_prepare(a); // Optional sounds can finish after Start.
    }
    a->audioFrame.clock += FW_TICK_DT;
    audio_reconcile(a, 0);
}
void audio_restore(App *a) {
    audio_change(a);
    audio_reconcile(a, (1u << LC_AUDIO_TRACKS) - 1);
}
void audio_submit(App *a) {
    bool changed = false;
    unsigned seek_mask = 0;
    for (unsigned k = 0; k < LC_AUDIO_TRACKS; ++k) {
        LcAudioCommand c = a->scene.tracks[k];
        a->scene.tracks[k] = (LcAudioCommand){0};
        if (c.action == LC_AUDIO_KEEP) {
            continue;
        }
        if (c.action == LC_AUDIO_STOP) {
            fw_audio_stop(a->localAudio, a->trackVoice[k]);
            a->trackVoice[k] = 0;
            a->trackPlan[k] = (LcAudioCommand){0};
            a->trackFinished[k] = false;
            changed = true;
        } else {
            if (!c.rate) {
                c.rate = 1;
            }
            if (!valid_track(&c) || effect_slot(a, c.id) < 0) {
                continue;
            }
            LcAudioCommand *old = &a->trackPlan[k];
            bool reset = old->action != LC_AUDIO_PLAY || strcmp(old->id, c.id) || old->loop != c.loop ||
                         old->start != c.start || old->offset != c.offset || old->rate != c.rate;
            if (!reset && old->kind == c.kind && old->gain == c.gain) {
                continue;
            }
            if (reset) {
                seek_mask |= 1u << k;
                a->trackFinished[k] = false;
            }
            if (strcmp(old->id, c.id) || old->loop != c.loop ||
                (reset && !fw_audio_playing(a->localAudio, a->trackVoice[k]))) {
                fw_audio_stop(a->localAudio, a->trackVoice[k]);
                a->trackVoice[k] = 0;
            }
            *old = c;
            if (c.kind == LC_AUDIO_MUSIC) {
                fw_audio_stop_bus(a->localAudio, MUSIC_BUS);
                if (a->audio && a->song) {
                    fw_audio_voice_gain(a->audio, a->song, 0, 300);
                }
            }
            changed = true;
        }
    }
    if (changed) {
        audio_change(a);
        audio_reconcile(a, seek_mask);
    }
}
