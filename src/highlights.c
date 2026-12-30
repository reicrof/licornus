#include "host.h"
void clear_highlight(Highlight *h) {
    free(h->frames);
    free(h->falls);
    free(h->sand);
    *h = (Highlight){0};
}
void clear_candidates(App *a) {
    replay_clear(&a->sandLog);
    clear_highlight(&a->best);
    for (unsigned i = 0; i < ARRAY(a->earlier); ++i) {
        clear_highlight(&a->earlier[i]);
    }
}

// Keep a bounded undo list outside the world. A clip can be many megabytes.
// Never offer a clip from a discarded future, even at the same rank.
void rewind_highlight(App *a) {
    while (a->best.frames && (a->best.tick > a->roundTicks || a->best.rank > a->round.rank)) {
        clear_highlight(&a->best);
        a->best = a->earlier[0];
        a->earlier[0] = a->earlier[1];
        a->earlier[1] = (Highlight){0};
    }
}
void record(const fw_game_t *g, const fw_simulation_track_t *track, void *dst) {
    App *a = g->state;
    if (track == a->track && a->screen == LIVE) {
        // Fieldwork exposes the already published range to sample callbacks.
        replay_record(dst, &a->sandLog, fw_track_range(track).last + 1, &a->scene);
    } else if (track == a->fallTrack && a->screen == LIVE) {
        memcpy(dst, &a->fallFrame, sizeof a->fallFrame);
    }
}
// The source ring holds 181 ticks. Start with its oldest requested samples
// and advance faster than the ring can evict them. Keep superseded candidates
// moving too, since rewinding can promote one back to best.
static void collect(App *a, Highlight *h, int budget) {
    int end = h->copied + budget;
    if (end > h->frame_count) {
        end = h->frame_count;
    }
    if (end <= h->copied) {
        return;
    }
    unsigned n = end - h->copied;
    fw_track_range_t part = {h->first_sample + h->copied, h->first_sample + end - 1};
    if (fw_track_copy(a->track, part, h->frames + h->copied, n * sizeof *h->frames) != n) {
        // Never publish a partial clip if a seek invalidated the source.
        clear_highlight(h);
        return;
    }
    for (int i = h->copied; a->fallTrack && i < end; ++i) {
        if (!h->frames[i].pose) {
            continue;
        }
        if (!h->falls) {
            h->falls = calloc(h->frame_count, sizeof(FallFrame));
        }
        uint64_t tick = h->first_sample + i;
        if (!h->falls ||
            !fw_track_copy(a->fallTrack, (fw_track_range_t){tick, tick}, &h->falls[i], sizeof(FallFrame))) {
            clear_highlight(h);
            return;
        }
    }
    h->copied = end;
}
static void nominate(App *a) {
    if (!a->track || a->round.rank <= a->best.rank || !a->roundTicks) {
        return;
    }
    fw_track_range_t range = fw_track_range(a->track);
    if (range.first > range.last) {
        return;
    }
    unsigned length = a->roundTicks < HIGHLIGHT_TICKS ? a->roundTicks : HIGHLIGHT_TICKS;
    if (range.last - range.first + 1 > length) {
        range.first = range.last - length + 1;
    }
    Highlight h = {
        .tick = a->roundTicks, .rank = a->round.rank, .index = a->current, .hero = a->round.hero};
    h.first_sample = range.first;
    h.frame_count = (int)(range.last - range.first + 1);
    h.frames = malloc(sizeof *h.frames * h.frame_count);
    if (!h.frames || !replay_capture(a->sandLog, h.first_sample, h.frame_count, &h.sand)) {
        clear_highlight(&h);
        return;
    }
    SET(h.label, "%s   /   %s", current(a)->title, a->round.event);
    clear_highlight(&a->earlier[1]);
    a->earlier[1] = a->earlier[0];
    a->earlier[0] = a->best;
    a->best = h;
}
void capture_highlight(App *a) {
    nominate(a);
    // Only the winner is needed when leaving LIVE. Finish it before playback
    // can seek directly to any frame, even for a last-tick nomination.
    if (a->round.winner != -1) {
        collect(a, &a->best, a->best.frame_count);
        return;
    }
    collect(a, &a->best, 3);
    for (unsigned i = 0; i < ARRAY(a->earlier); ++i) {
        collect(a, a->earlier + i, 3);
    }
}
static void retain(App *a) {
    if (a->party && a->best.frames) {
        for (int j = 0; j < 3; j++) {
            if (a->best.rank > a->reel[j].rank) {
                Highlight tmp = a->reel[j];
                a->reel[j] = a->best;
                a->best = tmp;
            }
        }
    }
    clear_candidates(a);
}
void skip(App *a) {
    if (a->play < 0) {
        retain(a);
        a->screen = RESULT;
    } else {
        a->screen = CHAMPION;
    }
}
