#include "../src/replay_scene.h"
#include <assert.h>
#include <stdlib.h>

// Compare against complete live scenes, not another invocation of the decoder.
static LcScene original[HIGHLIGHT_TICKS], decoded;
static ReplayFrame frames[HIGHLIGHT_TICKS];
static void check(const SandClip *clip, unsigned count) {
    for (unsigned i = count; i--;) {
        memset(&decoded, 0x55, sizeof decoded);
        replay_scene(&decoded, frames, clip, i);
        assert(!memcmp(&decoded, &original[i], sizeof decoded));
    }
}

int main(void) {
    SandLog *log = NULL;
    SandClip *clip = NULL;
    LcScene s = {.scenery = true, .volumes = 1, .volumeTime = 2.5f, .falling = 1};
    s.volume[0].density = .31f;
    replay_record(frames, &log, 1, &s);
    original[0] = s;
    assert(frames[0].pose && !log && replay_capture(log, 1, 1, &clip) && !clip);
    check(clip, 1);

    LcSand patch = {.width = 128};
    LcSandBlast blast = {0};
    ClientSand client = {0};
    enum { END = LC_LONG_CONTACTS + 100, START = END - HIGHLIGHT_TICKS + 1 };
    ReplayFrame discard;
    // Wrap the short queue, long queue, Fieldwork sample window and body
    // journal. The final clip begins with a blast older than its first frame.
    for (unsigned tick = 2; tick <= END; ++tick) {
        lc_sand_begin(&patch, &s.sandTracks);
        lc_imprint(&patch, tick, (LcVec){tick % 20, 0, 1}, tick * .01f, tick % 93 == 0);
        if (tick == START - 9 || tick == START + 20) {
            blast = (LcSandBlast){{3, 0, 4}, 8, tick};
        }
        s.sandHistory = (LcSandHistory){0};
        lc_sand_surface(&s, &patch, tick, 40, &blast);
        float x = (tick % 60) * .01f;
        lc_sand_stroke(&patch, &s.sandTracks, 7, tick, LC_TRACK_SLIDE, (LcXZ){x, 2}, (LcXZ){x + .01f, 2});
        sand_present(&client, &s);
        if (tick == 1000) {
            unsigned lines = s.sandTracks.sequence;
            assert(lines < 50);
            sand_present(&client, &s);
            assert(s.sandTracks.sequence == lines && s.sand.sequence == 999);
            client = (ClientSand){0};
            sand_restore(&client, &s);
        }
        LcSandHistory prior = s.sandHistory;
        assert(prior.sequence == tick - 1 &&
               prior.count == (tick - 1 > LC_LONG_CONTACTS ? LC_LONG_CONTACTS : tick - 1));
        if (tick == 900) {
            assert(prior.contacts[0].tick == 2 && s.sand.contacts[0].tick == 642);
            LcSandHistory late = {0};
            lc_sand_record(&late, &s.sand, 40);
            assert(late.count == LC_CONTACTS && late.sequence == s.sand.sequence);
        }
        if (tick % 3 == 0) {
            lc_sand_track(&patch, &s.bodyTracks, NULL, tick, LC_TRACK_DRAG, (LcXZ){0, 0}, (LcXZ){1, 1});
        }
        if (tick >= START) {
            original[tick - START] = s;
        }
        replay_record(tick < START ? &discard : &frames[tick - START], &log, tick, &s);
    }
    assert(s.sandHistory.blast[1].tick == START - 9);
    assert(replay_capture(log, START, HIGHLIGHT_TICKS, &clip));
    assert(replay_sand_bytes(clip) < 64000);
    check(clip, HIGHLIGHT_TICKS);
    printf("PASS wrapped sand replay and reverse seeks, %zu bytes of edits vs %zu bytes of journals\n",
           replay_sand_bytes(clip), (sizeof(LcScene) - sizeof(ReplayFrame) + 1) * HIGHLIGHT_TICKS);

    // Replace a future with an unchanged tick. The new clip must lose
    // the future blast. The old clip still owns everything after clearing.
    unsigned i = 18;
    s = original[i - 1];
    sand_restore(&client, &s);
    lc_sand_begin(&patch, &s.sandTracks);
    s.sandHistory = (LcSandHistory){0};
    lc_sand_surface(&s, &patch, START + i, 40, NULL);
    sand_present(&client, &s);
    assert(s.sandHistory.blast[0].tick == START - 9 &&
           s.sandHistory.sequence == original[i - 1].sandHistory.sequence);
    ReplayFrame changed;
    replay_record(&changed, &log, START + i, &s);
    SandClip *branch = NULL;
    assert(replay_capture(log, START, i + 1, &branch));
    replay_clear(&log);
    check(clip, HIGHLIGHT_TICKS);
    free(clip);
    original[i] = s;
    frames[i] = changed;
    check(branch, i + 1);
    free(branch);

    // Late opt-in, short-only clients, then switch off again. No paint
    // from a previous surface may survive the change or a direct seek.
    for (unsigned j = 0; j < 5; ++j) {
        s = (LcScene){0};
        if (j == 1 || j == 2) {
            lc_sand_surface(&s, &patch, j, 0, NULL);
        }
        if (j == 4) {
            lc_sand_surface(&s, &patch, j, 40, NULL);
        }
        original[j] = s;
        replay_record(frames + j, &log, 170 + j, &s);
    }
    assert(replay_capture(log, 170, 5, &clip));
    check(clip, 5);
    free(clip);
    replay_clear(&log);
    // A held image contributes only the sparse baseline, even while
    // the sand clock continues to advance.
    patch = (LcSand){.width = 128};
    lc_imprint(&patch, 1, (LcVec){0}, 0, false);
    for (unsigned j = 0; j < HIGHLIGHT_TICKS; ++j) {
        s = (LcScene){0};
        lc_sand_surface(&s, &patch, j + 1, 0, NULL);
        original[j] = s;
        replay_record(frames + j, &log, j + 1, &s);
    }
    assert(replay_capture(log, 1, HIGHLIGHT_TICKS, &clip));
    assert(replay_sand_bytes(clip) < 800);
    check(clip, HIGHLIGHT_TICKS);
    free(clip);
    replay_clear(&log);
}
