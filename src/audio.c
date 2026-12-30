#include "host.h"
enum { SFX_BUS, MUSIC_BUS, VOICE_BUS, LOCAL_BUSES };
void audio_change(App *a) {
    if (a->localAudio) {
        float gain = a->profile.effects * .1f;
        fw_audio_bus_gain(a->localAudio, SFX_BUS, gain * (a->speech ? .58f : 1));
        fw_audio_bus_gain(a->localAudio, VOICE_BUS, gain);
        fw_audio_bus_gain(a->localAudio, MUSIC_BUS, a->profile.music * .1f);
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
static void play_cue(App *a, const fw_audio_clip_t *clip, unsigned kind) {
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
// Resolve names while the emitting package is current. Never resubmit a replay frame.
void submit_cues(App *a) {
    LcCues *out = &a->scene.audio;
    for (unsigned k = 0; k < out->count && k < LC_CUES; k++) {
        LcCue *cue = &out->cues[k];
        cue->id[sizeof cue->id - 1] = 0;
        int slot = effect_slot(a, cue->id);
        const fw_audio_clip_t *clip = slot < 0 ? NULL : a->effects[slot];
        if (!clip || cue->kind > LC_ANNOUNCEMENT || !(cue->delay >= 0 && cue->delay <= 10)) {
            continue;
        }
        unsigned ticks = (unsigned)lroundf(cue->delay * RATE);
        if (!ticks) {
            play_cue(a, clip, cue->kind);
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
    if (a->speech && !fw_audio_playing(a->localAudio, a->speech)) {
        a->speech = 0;
        audio_change(a);
    }
    unsigned left = 0;
    for (unsigned k = 0; k < a->pendingCount; k++) {
        if (--a->pending[k].ticks == 0) {
            play_cue(a, a->effects[a->pending[k].slot], a->pending[k].kind);
        } else {
            a->pending[left++] = a->pending[k];
        }
    }
    a->pendingCount = left;
}
void clear_cues(App *a) {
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
    if (a->localAudio) {
        fw_audio_close(a->localAudio);
    }
    memset(a->effects, 0, sizeof a->effects);
    a->localAudio = NULL;
    a->localSound = a->localMusic = NULL;
    if (a->audio && a->song) {
        fw_audio_voice_gain(a->audio, a->song, .24f, 300);
    }
}
void pause_audio(App *a, bool pause) {
    if (a->localAudio) {
        fw_audio_pause_bus(a->localAudio, SFX_BUS, pause);
        fw_audio_pause_bus(a->localAudio, VOICE_BUS, pause);
    }
}
bool start_audio(App *a, Item *i) {
    stop_local(a);
    char file[620];
    SET(file, "%s/assets/audio/action.wav", i->dir);
    SDL_PathInfo stat;
    char music[620];
    SET(music, "%s/assets/audio/music.ogg", i->dir);
    if (a->audio && (i->effectCount || SDL_GetPathInfo(file, &stat) || SDL_GetPathInfo(music, &stat))) {
        unsigned budget[LOCAL_BUSES] = {16, 1, 1};
        a->localAudio = fw_audio_open(budget, LOCAL_BUSES);
        if (a->localAudio) {
            for (int k = 0; k < i->effectCount; k++) {
                char path[650];
                asset_path(path, sizeof path, &i->effects[k], i->dir);
                a->effects[k] = fw_audio_load(a->localAudio, path);
                if (!a->effects[k] && i->effects[k].required) {
                    report(a, i, "Cannot load sound %.130s", path);
                    stop_local(a);
                    return false;
                }
            }
            if (SDL_GetPathInfo(file, &stat)) {
                a->localSound = fw_audio_load(a->localAudio, file);
            }
            if (SDL_GetPathInfo(music, &stat)) {
                a->localMusic = fw_audio_load(a->localAudio, music);
            }
            if (a->localMusic) {
                fw_audio_voice_gain(a->audio, a->song, 0, 300);
                fw_audio_play(a->localAudio, MUSIC_BUS, a->localMusic, .27f, true);
            }
            audio_change(a);
        }
    }
    return true;
}
void round_sounds(App *a) {
    LcRound *r = &a->round;
    r->sound[sizeof r->sound - 1] = 0;
    for (char *id = r->sound; id && *id;) {
        char *next = strchr(id, ',');
        if (next) {
            *next++ = 0;
        }
        int slot = effect_slot(a, id);
        const fw_audio_clip_t *effect = slot < 0 ? NULL : a->effects[slot];
        if (effect || a->localSound) {
            play_cue(a, effect ? effect : a->localSound, LC_EFFECT);
        } else if (!strcmp(id, "tap")) {
            play_feedback(a, a->tap);
        }
        id = next;
    }
}
