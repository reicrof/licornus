/* Exercise the real host adapter with controlled mixer callback interleavings.
 * Fieldwork's offline mixer tests separately verify the device primitives. */
#include "../src/host.h"
#undef NDEBUG
#include <assert.h>

enum { TEST_BUSES = 7, TEST_VOICES = 64, FIRST_TRACK = 3 };
struct fw_audio_clip_t {
    fw_audio_load_state_t state;
    double duration;
};
typedef struct {
    bool active, loop;
    unsigned bus;
    double start, offset, duration;
    float pitch, gain;
} TestVoice;
struct fw_audio_t {
    double clock[TEST_BUSES];
    bool paused[TEST_BUSES];
    TestVoice voices[TEST_VOICES];
    unsigned next;
};
static fw_audio_t mixer;
static fw_audio_clip_t clips[2];
static unsigned clock_reads, writes, seeks, plays;
static double after_clock, after_first_play;
static bool fail_open;
static App *app;

static void advance(double dt) {
    for (unsigned b = 0; b < TEST_BUSES; ++b) {
        if (!mixer.paused[b]) {
            mixer.clock[b] += dt;
        }
    }
}
static double position(const TestVoice *v) {
    return v->offset + fmax(0, mixer.clock[v->bus] - v->start) * v->pitch;
}
static TestVoice *voice(fw_audio_playback_t id) {
    if (!id || id >= TEST_VOICES || !mixer.voices[id].active) {
        return NULL;
    }
    TestVoice *v = &mixer.voices[id];
    if (!v->loop && position(v) >= v->duration) {
        v->active = false;
        return NULL;
    }
    return v;
}
fw_audio_t *fw_audio_open(const unsigned *limits, unsigned count) {
    (void)limits;
    assert(count == TEST_BUSES);
    return fail_open ? NULL : &mixer;
}
void fw_audio_close(fw_audio_t *a) { (void)a; }
const char *fw_audio_error(void) { return "injected device failure"; }
void fw_audio_pause(fw_audio_t *a, bool paused) {
    ++writes;
    if (a) {
        for (unsigned b = 0; b < TEST_BUSES; ++b) {
            a->paused[b] = paused;
        }
    }
}
void fw_audio_bus_gain(fw_audio_t *a, unsigned bus, float gain) {
    (void)a;
    (void)bus;
    (void)gain;
    ++writes;
}
bool fw_audio_voice_gain(fw_audio_t *a, fw_audio_playback_t id, float gain, unsigned ms) {
    (void)a;
    (void)ms;
    ++writes;
    TestVoice *v = voice(id);
    if (v) v->gain = gain;
    return v != NULL;
}
bool fw_audio_voice_pitch(fw_audio_t *a, fw_audio_playback_t id, float pitch, unsigned ms) {
    (void)a;
    (void)ms;
    ++writes;
    TestVoice *v = voice(id);
    if (!v) {
        return false;
    }
    v->offset = position(v);
    v->start = fmax(v->start, mixer.clock[v->bus]);
    v->pitch = pitch;
    return true;
}
void fw_audio_stop(fw_audio_t *a, fw_audio_playback_t id) {
    (void)a;
    ++writes;
    if (id && id < TEST_VOICES) {
        mixer.voices[id].active = false;
    }
}
void fw_audio_stop_bus(fw_audio_t *a, unsigned bus) {
    (void)a;
    ++writes;
    for (unsigned i = 1; i < TEST_VOICES; ++i) {
        if (mixer.voices[i].bus == bus) {
            mixer.voices[i].active = false;
        }
    }
}
bool fw_audio_playing(fw_audio_t *a, fw_audio_playback_t id) { return a && voice(id); }
fw_audio_playback_t fw_audio_play_scheduled(fw_audio_t *a, unsigned bus, const fw_audio_clip_t *clip,
                                            fw_audio_schedule_t schedule) {
    double start = schedule.start, offset = schedule.offset;
    float pitch = schedule.pitch ? schedule.pitch : 1;
    bool loop = schedule.loop;
    ++writes;
    if (!a || !clip || clip->state != FW_AUDIO_READY) {
        return 0;
    }
    assert(++mixer.next < TEST_VOICES);
    fw_audio_playback_t id = mixer.next;
    mixer.voices[id] = (TestVoice){true, loop, bus, start, offset, clip->duration, pitch, schedule.gain};
    if (++plays == 1) {
        advance(after_first_play);
    }
    return voice(id) ? id : 0;
}
fw_audio_playback_t fw_audio_play(fw_audio_t *a, unsigned bus, const fw_audio_clip_t *clip, float gain,
                                  bool loop) {
    return fw_audio_play_scheduled(a, bus, clip, (fw_audio_schedule_t){.gain = gain, .loop = loop, .start = mixer.clock[bus]});
}
bool fw_audio_configure_spatial(fw_audio_t *a, const fw_audio_spatial_config_t *config) {
    return a && config->mode == FW_AUDIO_STEREO;
}
bool fw_audio_listener(fw_audio_t *a, fw_vec3_t at, fw_vec3_t forward, fw_vec3_t up) {
    return a && isfinite(at.x + forward.y + up.z);
}
fw_audio_playback_t fw_audio_play_at(fw_audio_t *a, unsigned bus, const fw_audio_clip_t *clip,
                                     fw_audio_source_t source) {
    assert(clip && clip->state == FW_AUDIO_READY);
    return fw_audio_play(a, bus, clip, source.gain, source.loop);
}
bool fw_audio_position(fw_audio_t *a, fw_audio_playback_t id, fw_vec3_t at) {
    return isfinite(at.x) && fw_audio_playing(a, id);
}
bool fw_audio_fade_stop(fw_audio_t *a, fw_audio_playback_t id, unsigned ms) {
    assert(ms > 0);
    fw_audio_stop(a, id);
    return true;
}
double fw_audio_clip_duration(const fw_audio_clip_t *clip) {
    return clip && clip->state == FW_AUDIO_READY ? clip->duration : 0;
}
double fw_audio_clock(fw_audio_t *a, unsigned bus) {
    ++clock_reads;
    double result = a ? a->clock[bus] : 0;
    advance(after_clock);
    return result;
}
bool fw_audio_playhead(fw_audio_t *a, fw_audio_playback_t id, fw_audio_playhead_t *out) {
    TestVoice *v = a ? voice(id) : NULL;
    if (!v) {
        return false;
    }
    double pos = position(v);
    *out = (fw_audio_playhead_t){.position = v->loop ? fmod(pos, v->duration) : pos,
                                 .duration = v->duration,
                                 .delay = fmax(0, v->start - mixer.clock[v->bus]),
                                 .paused = mixer.paused[v->bus]};
    return true;
}
bool fw_audio_seek(fw_audio_t *a, fw_audio_playback_t id, double pos) {
    (void)a;
    ++writes;
    ++seeks;
    TestVoice *v = voice(id);
    if (!v) {
        return false;
    }
    v->offset = pos;
    v->start = fmax(v->start, mixer.clock[v->bus]);
    return true;
}
const fw_audio_clip_t *fw_audio_load_async(fw_audio_t *a, const char *path) {
    (void)a;
    if (strstr(path, "music1.ogg")) {
        return &clips[1];
    }
    assert(app->audioLoadIndex < 2);
    return &clips[app->audioLoadIndex];
}
fw_audio_load_state_t fw_audio_clip_status(const fw_audio_clip_t *clip) {
    return clip ? clip->state : FW_AUDIO_FAILED;
}
const char *fw_asset_file(const char *source, char *path, size_t capacity) {
    (void)path;
    (void)capacity;
    return source;
}
bool SDL_GetPathInfo(const char *path, SDL_PathInfo *info) {
    (void)info;
    return strstr(path, "music1.ogg") != NULL;
}
void asset_path(char *path, size_t cap, const Asset *asset, const char *dir) {
    (void)asset;
    (void)dir;
    snprintf(path, cap, "test.wav");
}
void report(App *a, Item *i, const char *fmt, ...) {
    (void)a;
    (void)i;
    (void)fmt;
}

static void reset(void) {
    free(app);
    app = calloc(1, sizeof *app);
    assert(app);
    mixer = (fw_audio_t){0};
    for (unsigned b = 0; b < TEST_BUSES; ++b) {
        mixer.clock[b] = 10;
    }
    clips[0] = (fw_audio_clip_t){FW_AUDIO_READY, 2};
    clips[1] = (fw_audio_clip_t){FW_AUDIO_LOADING, 2};
    clock_reads = writes = seeks = plays = 0;
    after_clock = after_first_play = 0;
    fail_open = false;
    app->current = 0;
    app->total = 1;
    app->items[0].effectCount = 2;
    strcpy(app->items[0].effects[0].name, "ready");
    strcpy(app->items[0].effects[1].name, "pending");
    app->localAudio = &mixer;
    app->effects[0] = &clips[0];
    app->effects[1] = &clips[1];
    app->audioAssets[0] = (LcAudioAsset){.state = LC_LOAD_READY, .duration = 2};
    app->audioAssets[1].state = LC_LOAD_PENDING;
}
static LcAudioCommand plan(bool loop) {
    return (LcAudioCommand){.action = LC_AUDIO_PLAY,
                            .kind = LC_AUDIO_EFFECT,
                            .id = "ready",
                            .gain = 1,
                            .rate = 1,
                            .loop = loop};
}
static void cues(void) {
    reset();
    app->scene.audio = (LcCues){.count = 1, .cues = {{.id = "ready", .kind = LC_ANNOUNCEMENT}}};
    submit_cues(app);
    fw_audio_playback_t first = app->speech;
    assert(first);
    for (unsigned state = LC_LOAD_PENDING; state <= LC_LOAD_FAILED; ++state) {
        if (state == LC_LOAD_READY) {
            continue;
        }
        app->audioAssets[1].state = state;
        for (unsigned delayed = 0; delayed < 2; ++delayed) {
            app->scene.audio = (LcCues){
                .count = 1,
                .cues = {{.id = "pending", .kind = LC_ANNOUNCEMENT, .delay = delayed * FW_TICK_DT}}};
            submit_cues(app);
            tick_cues(app);
            assert(app->speech == first && voice(first) && !app->pendingCount);
        }
    }
    app->audioAssets[1].state = LC_LOAD_PENDING;
    app->scene.audio =
        (LcCues){.count = 1, .cues = {{.id = "pending", .kind = LC_ANNOUNCEMENT, .delay = FW_TICK_DT}}};
    submit_cues(app);
    clips[1].state = FW_AUDIO_READY;
    app->audioAssets[1].state = LC_LOAD_READY;
    tick_cues(app);
    assert(app->speech != first && voice(app->speech) && !voice(first));
    puts("PASS pending/failed optional announcements preserve speech; delayed readiness is checked when "
         "due");
}
static void fill_pending(void) {
    for (unsigned k = 0; k < LC_PENDING_CUES; ++k) {
        app->scene.audio =
            (LcCues){.count = 1, .cues = {{.id = "pending", .kind = LC_EFFECT, .delay = 10}}};
        submit_cues(app);
    }
}
static void failed_queue(void) {
    reset();
    app->items[0].effects[0].required = true;
    app->audioAssets[1].state = LC_LOAD_FAILED;
    clips[1].state = FW_AUDIO_FAILED;
    app->effects[1] = NULL;
    fill_pending();
    assert(!app->pendingCount);
    app->scene.audio =
        (LcCues){.count = 1, .cues = {{.id = "ready", .kind = LC_ANNOUNCEMENT, .delay = FW_TICK_DT}}};
    submit_cues(app);
    tick_cues(app);
    assert(app->speech && voice(app->speech) && !app->pendingCount);

    reset();
    fill_pending();
    assert(app->pendingCount == LC_PENDING_CUES);
    // Publication may happen after tick_cues and before the next scene submits.
    app->audioAssets[1].state = LC_LOAD_FAILED;
    app->effects[1] = NULL;
    app->scene.audio =
        (LcCues){.count = 1, .cues = {{.id = "ready", .kind = LC_ANNOUNCEMENT, .delay = FW_TICK_DT}}};
    submit_cues(app);
    assert(app->pendingCount == 1 && app->pending[0].slot == 0);
    tick_cues(app);
    assert(app->speech && voice(app->speech) && !app->pendingCount);

    reset();
    app->scene.audio =
        (LcCues){.count = 3,
                 .cues = {{.id = "ready", .kind = LC_ANNOUNCEMENT, .delay = 2 * FW_TICK_DT},
                          {.id = "pending", .kind = LC_EFFECT, .delay = 10},
                          {.id = "ready", .kind = LC_ANNOUNCEMENT, .delay = 3 * FW_TICK_DT}}};
    submit_cues(app);
    app->audioAssets[1].state = LC_LOAD_FAILED;
    tick_cues(app); // No submission: normal ticking also releases failed entries.
    assert(app->pendingCount == 2 && app->pending[0].ticks == 1 && app->pending[1].ticks == 2);
    tick_cues(app);
    fw_audio_playback_t first = app->speech;
    assert(first && app->pendingCount == 1 && app->pending[0].ticks == 1);
    tick_cues(app);
    assert(!app->pendingCount && app->speech != first && !voice(first));
    puts("PASS failed optional cues cannot starve required announcements; pruning preserves deadlines and "
         "order");
}
static void scheduling(void) {
    for (unsigned future = 0; future < 2; ++future) {
        reset();
        app->audioFrame.clock = 1;
        LcAudioCommand c = plan(true);
        c.start = 1 + future * .1;
        c.rate = .5f;
        c.offset = .25;
        c.gain = future ? 0 : .25f;
        app->scene.tracks[0] = app->scene.tracks[1] = c;
        after_clock = .01;
        after_first_play = .02;
        audio_submit(app);
        TestVoice *a = voice(app->trackVoice[0]), *b = voice(app->trackVoice[1]);
        assert(a && b && a->start == b->start && fabs(position(a) - position(b)) < 1e-9);
        assert(a->gain == c.gain && b->gain == c.gain && a->pitch == c.rate && a->loop == c.loop);
        assert(a->offset == c.offset && a->start == 10 + future * .1);
        assert(!seeks); // Do not erase the engine's late catch-up with an initial seek.
        after_clock = after_first_play = 0;
        pause_audio(app, true);
        double pos = position(a), clock = mixer.clock[FIRST_TRACK];
        advance(.2);
        assert(position(a) == pos && mixer.clock[FIRST_TRACK] == clock);
        pause_audio(app, false);
        advance(.2);
        app->audioFrame.clock += .23;
        assert(fabs(position(a) - position(b)) < 1e-9);
        unsigned before = writes, reads = clock_reads;
        c.rate = .5f;
        // Identical semantic values, even if bytes after the ID terminator differ.
        c.id[20] = 'x';
        app->scene.tracks[0] = app->scene.tracks[1] = c;
        audio_submit(app);
        assert(writes == before && clock_reads == reads);
        app->scene.tracks[0] = c;
        app->scene.tracks[0].gain = .5f;
        audio_submit(app);
        assert(writes > before && !seeks && voice(app->trackVoice[0]) == a && a->gain == .5f);
    }
    puts("PASS common deadlines, late pitched starts, grouped pause, and unchanged PLAY without mixer "
         "writes");
}
static void reloading(void) {
    for (unsigned loop = 0; loop < 2; ++loop) {
        reset();
        app->scene.tracks[0] = plan(loop);
        audio_submit(app);
        fw_audio_playback_t id = app->trackVoice[0];
        advance(1.5);
        app->audioFrame.clock = 1.5;
        clips[0].duration = 1; // Existing voices retain their original 2-second samples.
        audio_reconcile(app, 0);
        assert(voice(id) && app->audioFrame.tracks[0].duration == 2);
        assert(fabs(app->audioFrame.tracks[0].position - 1.5) < 1e-9 && !seeks);
        advance(.75);
        app->audioFrame.clock = 2.25;
        audio_reconcile(app, 0);
        assert(app->audioFrame.tracks[0].duration == 2);
        assert(app->audioFrame.tracks[0].playing == (bool)loop);
        if (!loop) {
            assert(app->trackFinished[0] && app->audioFrame.tracks[0].position == 2);
            clips[0].duration = 4;
            audio_reconcile(app, 0);
            assert(app->audioFrame.tracks[0].duration == 2 && !app->audioFrame.tracks[0].playing);
        }
        app->scene.tracks[0].action = LC_AUDIO_STOP;
        audio_submit(app);
        app->scene.tracks[0] = plan(loop);
        app->scene.tracks[0].start = app->audioFrame.clock;
        audio_submit(app);
        assert(app->audioFrame.tracks[0].duration == clips[0].duration);
    }
    puts(
        "PASS reload preserves active/finished duration and loop phase; new playback uses the new version");
}
static void loading(void) {
    reset();
    app->audio = &mixer;
    app->items[0].effects[0].required = true;
    clips[0].state = FW_AUDIO_LOADING;
    start_audio(app, &app->items[0]);
    assert(app->prep.context.resources == LC_LOAD_PENDING);
    audio_prepare(app);
    assert(app->prep.context.resources == LC_LOAD_PENDING);
    clips[0].state = FW_AUDIO_READY;
    audio_prepare(app);
    assert(app->prep.context.resources == LC_LOAD_READY && app->audioAssets[1].state == LC_LOAD_PENDING);
    clips[1].state = FW_AUDIO_FAILED;
    audio_prepare(app);
    assert(app->prep.context.resources == LC_LOAD_READY && app->audioAssets[1].state == LC_LOAD_FAILED);
    assert(!audio_prepare(app)); // Completed loading is stable, with no repeated refresh.
    clips[0].state = FW_AUDIO_FAILED;
    start_audio(app, &app->items[0]);
    audio_prepare(app);
    audio_prepare(app);
    assert(app->prep.context.resources == LC_LOAD_FAILED);
    clips[0].state = FW_AUDIO_READY;
    start_audio(app, &app->items[0]);
    audio_prepare(app);
    audio_prepare(app);
    assert(app->prep.context.resources == LC_LOAD_READY);
    fail_open = true;
    start_audio(app, &app->items[0]);
    assert(app->prep.context.resources == LC_LOAD_FAILED);
    app->audio = NULL;
    start_audio(app, &app->items[0]);
    assert(app->prep.context.resources == LC_LOAD_READY && !app->localAudio);
    puts("PASS required/optional loading, stable readiness, device failure, retry and virtual output");
}
static void spatial_and_music(void) {
    reset();
    app->round.winner = -1;
    app->round.music = 1;
    assert(lc_sound_at(&app->round, "pending", (LcVec){0}, 1, 10));
    assert(lc_loop_at(&app->round, 0, "ready", (LcVec){0}, 1, 10, 1, 1));
    round_sounds(app);
    fw_audio_playback_t loop = app->loop[0].voice;
    assert(loop && plays == 1 && !app->loadingTrack);
    app->audioLoadIndex = 4;
    app->round.sources = 0;
    round_sounds(app);
    assert(app->loadingTrack == 1 && !app->musicSlot && app->loop[0].voice == loop);
    app->round.loops = 0;
    app->round.music = LC_MUSIC_SILENT;
    round_sounds(app);
    assert(!voice(loop) && app->musicSlot == LC_MUSIC_SILENT);
    clips[1].state = FW_AUDIO_READY;
    round_sounds(app);
    assert(!app->loadingTrack && plays == 1);
    app->round.music = 1;
    round_sounds(app);
    round_sounds(app);
    assert(app->musicSlot == 1 && plays == 2);
    puts("PASS pending spatial effects, loop updates and music changes during asynchronous decode");
}
int main(void) {
    spatial_and_music();
    cues();
    failed_queue();
    scheduling();
    reloading();
    loading();
    free(app);
    return 0;
}
