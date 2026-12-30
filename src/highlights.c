#include "host.h"
void clear_highlight(Highlight *h) {
    free(h->frames);
    free(h->falls);
    *h = (Highlight){0};
}
void clear_candidates(App *a) {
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
    const App *a = g->state;
    if (track == a->track && a->screen == LIVE) {
        memcpy(dst, &a->scene, sizeof a->scene);
    } else if (track == a->fallTrack && a->screen == LIVE) {
        memcpy(dst, &a->fallFrame, sizeof a->fallFrame);
    }
}
// Copy candidates while their samples remain in Fieldwork's bounded track.
void capture_highlight(App *a) {
    if (!a->track || a->round.rank <= a->best.rank || !a->roundTicks) {
        return;
    }
    fw_track_range_t range = fw_track_range(a->track);
    if (range.first > range.last) {
        return;
    }
    unsigned length = a->roundTicks < 180 ? a->roundTicks : 180;
    if (range.last - range.first + 1 > length) {
        range.first = range.last - length + 1;
    }
    Highlight h = {
        .tick = a->roundTicks, .rank = a->round.rank, .index = a->current, .hero = a->round.hero};
    h.frames = malloc(sizeof(LcScene) * length);
    if (!h.frames) {
        return;
    }
    h.frame_count = fw_track_copy(a->track, range, h.frames, sizeof(LcScene) * length);
    if (!h.frame_count) {
        free(h.frames);
        return;
    }
    for (int j = 0; a->fallTrack && j < h.frame_count; j++) {
        if (!h.frames[j].falling && !h.frames[j].fragments && !h.frames[j].recovering) {
            continue;
        }
        h.falls = malloc(sizeof(FallFrame) * length);
        if (h.falls && fw_track_copy(a->fallTrack, range, h.falls, sizeof(FallFrame) * length) !=
                           (unsigned)h.frame_count) {
            free(h.falls);
            h.falls = NULL;
        }
        break;
    }
    SET(h.label, "%s   /   %s", current(a)->title, a->round.event);
    clear_highlight(&a->earlier[1]);
    a->earlier[1] = a->earlier[0];
    a->earlier[0] = a->best;
    a->best = h;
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
