#include "host.h"

#define CHECK(test, message)                                                                               \
    do {                                                                                                   \
        if (!(test)) {                                                                                     \
            fprintf(stderr, "FAIL preparation/audio stage %d: %s (%s)\n", a->script, message, a->notice);  \
            fw_game_exit(g, 1);                                                                            \
            return;                                                                                        \
        }                                                                                                  \
    } while (0)
static unsigned waited;
static double pausedClock, anchor;
static fw_audio_playhead_t pausedHead;
static fw_audio_playback_t carried;
static const void *prepared;
static int fixture;
static void *savedSound;
static size_t savedBytes;
static char soundPath[1024];
static bool ready(const App *a) {
    return a->prep.loading.state == LC_LOAD_READY && a->prep.context.resources == LC_LOAD_READY;
}
void preparation_audio_cases(fw_game_t *g) {
    App *a = g->state;
    CHECK(++waited < 30000, "timeout");
    switch (a->script) {
    case 0: {
        const char *name = getenv("LC_SYNC_VARIANT");
        if (!name) {
            name = "synchronized_preparation";
        }
        fixture = -1;
        for (int i = 0; i < a->total; ++i) {
            if (!strcmp(a->items[i].id, name)) {
                fixture = i;
            }
        }
        CHECK(fixture >= 0, "package discovered");
        // Exercise the actual asynchronous mixer even in the rendererless run.
        if (!a->audio) {
            a->audio = fw_audio_open((unsigned[]){1, 16}, 2);
        }
        CHECK(a->audio, "dummy mixer available");
        a->bots = 1;
        start(g, fixture);
        CHECK(a->screen == HOW && !a->prep.practiceStarted, "loading gates exercise");
        const char *allocation = getenv("LC_TEST_ALLOC_SIZE");
        if (allocation && !strcmp(allocation, "65543")) {
            CHECK(a->prep.loading.state == LC_LOAD_FAILED && !a->prep.preflightActive,
                  "preparation allocation failure owns no instance");
        }
        preparation_start(g);
        CHECK(a->screen == HOW && a->prep.preflightActive, "early Start waits / allocation retries");
        ++a->script;
        break;
    }
    case 1: {
        if (!ready(a)) {
            return;
        }
        CHECK(a->prep.context.settings.round.value[3] == 7 &&
                  strstr(a->prep.guide.blocks[0].text, "Delivered 7"),
              "external guide/settings refresh");
        CHECK(!a->prep.focused, "preparation runs without focus");
        prepared = a->prep.preflight;
        preparation_action(g, 1, 1);
        CHECK(!ready(a) && !a->prep.practiceStarted && prepared == a->prep.preflight,
              "reload suspends practice without replacing preparation");
        unsigned expected = a->prep.practiceSeed;
        lc_draw(&expected, 0x7fffffff);
        preparation_action(g, 1, 4);
        CHECK(ready(a) && a->prep.practiceStarted && a->prep.practiceSeed == expected &&
                  prepared == a->prep.preflight,
              "pending-to-ready restart creates practice exactly once");
        const char *allocation = getenv("LC_TEST_ALLOC_SIZE");
        if (allocation && !strcmp(allocation, "65549")) {
            CHECK(!a->prep.customPracticeActive, "one failed attempt is not retried by the same action");
            preparation_focus(a, true);
            preparation_practice(g);
            CHECK(!a->prep.focused && !a->prep.customPracticeActive && a->prep.practiceSeed == expected,
                  "allocation failure stays blocked without per-tick retries");
            puts("PASS one creation attempt on restart allocation failure");
        }
        preparation_action(g, 1, 5);
        CHECK(!ready(a) && !a->prep.practiceStarted && a->prep.practiceSeed == expected,
              "restart stays suspended while preparation is pending");
        preparation_action(g, 1, 1);
        ++a->script;
        break;
    }
    case 2: {
        if (!ready(a)) {
            return;
        }
        CHECK(prepared == a->prep.preflight, "independent lifetime survived exercise reset");
        preparation_action(g, 1, 2);
        CHECK(a->prep.loading.state == LC_LOAD_FAILED && !a->prep.practiceStarted,
              "delivery failure gates Start");
        unsigned expected = a->prep.practiceSeed;
        lc_draw(&expected, 0x7fffffff);
        preparation_action(g, 1, 4);
        CHECK(ready(a) && a->prep.practiceStarted && a->prep.practiceSeed == expected,
              "failed-to-ready restart creates practice exactly once");
        preparation_action(g, 1, 2);
        CHECK(a->prep.loading.state == LC_LOAD_FAILED && !a->prep.practiceStarted,
              "second delivery failure releases practice");
        preparation_start(g);
        CHECK(a->screen == HOW && a->prep.loading.state == LC_LOAD_PENDING,
              "Start retries failed preparation");
        ++a->script;
        break;
    }
    case 3:
        if (!ready(a)) {
            return;
        }
        preparation_action(g, 1, 3);
        CHECK(a->prep.loading.state == LC_LOAD_FAILED && a->prep.context.settings.round.value[3] == 7,
              "invalid async draft rejected atomically");
        preparation_action(g, 1, 0);
        CHECK(a->prep.loading.state == LC_LOAD_PENDING, "configuration can recover failed preparation");
        ++a->script;
        break;
    case 4: {
        if (!ready(a)) {
            return;
        }
        unsigned expected = a->prep.practiceSeed;
        lc_draw(&expected, 0x7fffffff);
        preparation_action(g, 1, 4);
        CHECK(ready(a) && a->prep.practiceStarted && a->prep.practiceSeed == expected,
              "ready-to-ready restart creates practice exactly once");
        preparation_action(g, 1, 4);
        CHECK(a->prep.practiceSeed == expected, "unchanged restart action is a no-op");
        puts("PASS preparation restarts create at most one exercise per action");
        preparation_start(g);
        CHECK(a->screen == COUNTDOWN && a->prep.flow.phase == LC_PREP_CINEMATIC, "ready begins cinematic");
        CHECK(!a->trackVoice[2] && a->trackVoice[0] && a->trackVoice[1] &&
                  a->trackVoice[0] != a->trackVoice[1],
              "practice audio isolated, two independent scheduled tracks");
        CHECK(fw_audio_playhead(a->localAudio, a->trackVoice[0], &pausedHead) && pausedHead.delay > 0,
              "scheduled future start");
        carried = a->trackVoice[0];
        preparation_draw(a);
        preparation_draw(a);
        CHECK(a->trackVoice[0] == carried, "redraw does not resubmit commands");
        anchor = a->trackPlan[0].start;
        pause_game(g, true);
        pausedClock = a->audioFrame.clock;
        CHECK(fw_audio_playhead(a->localAudio, a->trackVoice[0], &pausedHead), "paused playhead");
        fw_audio_playhead_t paired;
        CHECK(fw_audio_playhead(a->localAudio, a->trackVoice[1], &paired) && paired.paused &&
                  fabs(paired.delay - pausedHead.delay) <= 1.0 / 48000 &&
                  fabs(pausedHead.position - paired.position - .2) <= 1.0 / 48000,
              "equal starts and source offsets survive atomic pause");
        ++a->script;
        break;
    }
    case 5: {
        fw_audio_playhead_t now;
        CHECK(a->audioFrame.clock == pausedClock &&
                  fw_audio_playhead(a->localAudio, a->trackVoice[0], &now) && now.paused &&
                  now.position == pausedHead.position && now.delay == pausedHead.delay,
              "pause freezes scheduled audio");
        pause_game(g, false);
        ++a->script;
        break;
    }
    case 6:
        if (a->prep.flow.phase != LC_PREP_BRIEFING) {
            return;
        }
        CHECK(a->trackPlan[0].start == anchor && a->trackVoice[0], "cinematic-to-briefing retains music");
        carried = a->trackVoice[0];
        ++a->script;
        break;
    case 7:
        if (a->prep.flow.phase != LC_PREP_COUNTDOWN) {
            return;
        }
        CHECK(a->trackVoice[0] == carried && a->trackPlan[0].start == anchor,
              "briefing-to-countdown keeps identity");
        ++a->script;
        break;
    case 8: {
        if (a->screen != LIVE) {
            return;
        }
        CHECK(a->prep.preflightActive && a->trackVoice[0] == carried && a->trackPlan[0].start == anchor,
              "live handoff preserves prepared data and music");
        CHECK(!a->trackVoice[1] && !a->audioFrame.tracks[1].playing, "one-shot ends without restarting");
        history_save(g, fw_world_root(g->level));
        double clock = a->audioFrame.clock;
        a->audioFrame.clock += .6;
        audio_reconcile(a, true);
        history_restore(g, fw_world_root(g->level));
        CHECK(a->audioFrame.clock == clock && a->trackVoice[0] && a->trackVoice[0] != carried,
              "restore reconciles from values, never stale handles");
        LcAudioCommand plan = a->trackPlan[0];
        a->scene.tracks[0] = plan;
        a->scene.tracks[0].offset = NAN;
        audio_submit(a);
        CHECK(a->trackPlan[0].offset == plan.offset, "invalid audio command leaves current track intact");
        a->scene.tracks[0] = plan;
        a->scene.tracks[0].start = a->audioFrame.clock;
        a->scene.tracks[0].offset = .8;
        audio_submit(a);
        fw_audio_playhead_t head;
        CHECK(fw_audio_playhead(a->localAudio, a->trackVoice[0], &head) && fabs(head.position - .8) < .04,
              "same asset explicit seek");
        // Hold the mixer to inspect correction deterministically through its
        // public API: small seam-crossing error uses pitch, large error seeks.
        pause_audio(a, true);
        a->scene.tracks[0] = plan;
        a->scene.tracks[0].start = a->audioFrame.clock;
        a->scene.tracks[0].offset = .02;
        audio_submit(a);
        CHECK(fw_audio_seek(a->localAudio, a->trackVoice[0], 1.98), "set small wrapped drift");
        audio_reconcile(a, 0);
        CHECK(fw_audio_playhead(a->localAudio, a->trackVoice[0], &head) &&
                  fabs(head.position - 1.98) < .0001,
              "small wrapped drift avoids a discontinuous seek");
        CHECK(fw_audio_seek(a->localAudio, a->trackVoice[0], .52), "set large drift");
        audio_reconcile(a, 0);
        CHECK(fw_audio_playhead(a->localAudio, a->trackVoice[0], &head) &&
                  fabs(head.position - .02) < .0001,
              "large drift seeks to host timeline");
        pause_audio(a, false);
        // Model the mixer completing between fixed ticks; identical intent must
        // not restart the remaining fraction of a one-shot.
        a->scene.tracks[3] = (LcAudioCommand){.action = LC_AUDIO_PLAY,
                                              .id = "pulse",
                                              .start = a->audioFrame.clock,
                                              .offset = 1.99,
                                              .gain = .1f};
        LcAudioCommand once = a->scene.tracks[3];
        audio_submit(a);
        CHECK(a->trackVoice[3] && fw_audio_seek(a->localAudio, a->trackVoice[3], 2),
              "finish one-shot in mixer");
        audio_reconcile(a, 0);
        a->scene.tracks[3] = once;
        audio_submit(a);
        CHECK(!a->trackVoice[3] && !a->audioFrame.tracks[3].playing, "finished tail never restarts");
        once.offset = 1.98; // Even a tiny explicit backwards seek starts a new intent.
        a->scene.tracks[3] = once;
        audio_submit(a);
        CHECK(a->trackVoice[3], "small explicit seek revives completed one-shot");
        once.offset = .8;
        once.start = a->audioFrame.clock + .2;
        const fw_audio_clip_t *clip = a->effects[0];
        fw_audio_stop(a->localAudio, a->trackVoice[3]);
        a->effects[0] = NULL;
        a->scene.tracks[3] = once;
        audio_submit(a);
        CHECK(!a->audioFrame.tracks[3].available && a->audioFrame.tracks[3].playing &&
                  fabs(a->audioFrame.tracks[3].delay - .2) < .001 && a->audioFrame.tracks[3].position == .8,
              "virtual playhead when output is unavailable");
        a->effects[0] = clip;
        a->round.winner = 0;
        ++a->script;
        break;
    }
    case 9:
        CHECK(a->screen == RESULT || a->screen == PLAYBACK, "result reached");
        CHECK(!a->trackVoice[0] && a->trackPlan[0].action == LC_AUDIO_KEEP, "result stops managed audio");
        start(g, fixture);
        ++a->script;
        break;
    case 10:
        if (!ready(a)) {
            return;
        }
        preparation_start(g);
        CHECK(a->prep.flow.phase == LC_PREP_BRIEFING && !a->trackVoice[0],
              "repeat skips opening and its song");
        leave(g);
        start(g, fixture);
        ++a->script;
        break;
    case 11:
        if (!ready(a)) {
            return;
        }
        preparation_start(g);
        CHECK(a->prep.flow.phase == LC_PREP_CINEMATIC && a->trackVoice[0], "new session has opening audio");
        preparation_vote(g);
        CHECK(a->prep.flow.phase == LC_PREP_BRIEFING && !a->trackVoice[0],
              "majority skip stops outgoing tracks");
        leave(g);
        // Remove a required resource after discovery, before asynchronous load.
        SET(soundPath, "%s%s/assets/audio/pulse.wav", SDL_GetBasePath(), a->items[fixture].dir);
        savedSound = SDL_LoadFile(soundPath, &savedBytes);
        CHECK(savedSound && SDL_SaveFile(soundPath, "broken", 6), "prepare missing/corrupt resource case");
        start(g, fixture);
        ++a->script;
        break;
    case 12: {
        if (a->prep.context.resources != LC_LOAD_FAILED) {
            return;
        }
        CHECK(a->screen == HOW && !a->prep.practiceStarted,
              "required decode failure blocks practice and play");
        CHECK(SDL_SaveFile(soundPath, savedSound, savedBytes), "restore resource for retry");
        SDL_free(savedSound);
        savedSound = NULL;
        double clock = a->audioFrame.clock;
        preparation_start(g);
        CHECK(a->screen == HOW && a->audioFrame.clock == clock, "audio retry preserves preparation clock");
        ++a->script;
        break;
    }
    case 13:
        if (!ready(a)) {
            return;
        }
        leave(g);
        start(g, fixture);
        CHECK(a->screen == HOW && a->prep.preflightActive, "cancellation while loading");
        leave(g);
        CHECK(!a->prep.preflight && !a->prep.preflightActive && !a->localAudio && !a->trackVoice[0],
              "cancel joins resource worker and releases preparation before unload");
        printf("PASS synchronized audio and independent preparation (%s)\n",
               getenv("LC_SYNC_VARIANT") ? getenv("LC_SYNC_VARIANT") : "no practice");
        fw_game_exit(g, 0);
        break;
    }
}
