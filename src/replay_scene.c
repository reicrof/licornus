#include "replay_scene.h"
#include <stdlib.h>

// Local presentation state. Only the materialized scene is needed to
// restore it. Fieldwork already checkpoints that scene using world deltas.
void sand_restore(ClientSand *client, const LcScene *s) {
    client->patch = s->sand;
    client->objects = s->sandTracks;
    client->extended = s->sandHistory;
}

void sand_present(ClientSand *client, LcScene *s) {
    LcSand *p = &client->patch;
    const LcSand *input = &s->sand;
    if (!(input->width > 0 && input->width <= 500)) {
        if (p->width) {
            *client = (ClientSand){0};
        }
        return;
    }
    if (input->tick < p->tick || input->width != p->width ||
        memcmp(&input->center, &p->center, sizeof p->center)) {
        *client = (ClientSand){0};
    }
    // Resizing or redrawing an inactive practice viewport does not stamp twice.
    if (!p->width || p->tick != input->tick) {
        p->center = input->center;
        p->width = input->width;
        p->tick = input->tick;
        unsigned n = input->sequence < LC_CONTACTS ? input->sequence : LC_CONTACTS;
        for (unsigned i = n; i; --i) {
            p->contacts[p->sequence++ % LC_CONTACTS] = input->contacts[(input->sequence - i) % LC_CONTACTS];
        }
        const LcSandTracks *q = &s->sandTracks;
        n = q->sequence < LC_SAND_TRACKS ? q->sequence : LC_SAND_TRACKS;
        for (unsigned i = n; i; --i) {
            lc_sand_append(&client->objects, NULL, q->ring[(q->sequence - i) % LC_SAND_TRACKS]);
        }
        LcSandHistory *h = &client->extended;
        lc_sand_record(h, p, s->sandHistory.recovery);
        const LcSandBlast *blast = &s->sandHistory.blast[0];
        if (blast->radius > 0 && memcmp(blast, &h->blast[0], sizeof *blast)) {
            lc_sand_blast(h, blast->tick, blast->at, blast->radius);
        }
    }
    s->sand = *p;
    s->sandTracks = client->objects;
    s->sandHistory = client->extended;
}

// A contact ring wraps, and a sliding object may lengthen a much older
// stroke in place. Capture changed slots, including writes back to zero.
// Fixed-size pieces avoid storing a second copy of any unchanged trail.
typedef struct {
    LcContact contacts[LC_CONTACTS];
    LcSandTracks objects, bodies;
    LcSandHistory extended;
} Journals;
_Static_assert(offsetof(LcScene, sandHistory) + sizeof(LcSandHistory) == sizeof(LcScene),
               "Include new scene fields in ReplayFrame");
_Static_assert(sizeof(ReplayFrame) + sizeof(Journals) == sizeof(LcScene) + sizeof(bool),
               "Check the replay layout against the SDK");

enum { WORD = 4, WORDS = sizeof(Journals) / WORD };
_Static_assert(sizeof(Journals) % WORD == 0 && WORDS <= UINT16_MAX, "journal index fits");
typedef struct {
    uint16_t index;
    unsigned char value[WORD];
} Change;
typedef struct {
    unsigned count, capacity;
    Change *items;
} Delta;

struct SandLog {
    uint64_t first, last;
    Journals before, latest;
    Delta slot[TRACK_TICKS];
};

// Each nomination owns a sparse starting image and a packed sequence of
// edits. Neither a branch nor reusing a ring slot can mutate a saved clip.
struct SandClip {
    unsigned end[HIGHLIGHT_TICKS];
    Change changes[];
};

static void apply(Journals *to, const Change *items, unsigned count) {
    for (unsigned i = 0; i < count; ++i) {
        memcpy((unsigned char *)to + items[i].index * WORD, items[i].value, WORD);
    }
}

static unsigned changes(const Journals *from, const Journals *to, Change *out) {
    unsigned count = 0;
    const unsigned char *a = (const unsigned char *)from, *b = (const unsigned char *)to;
    for (unsigned i = 0; i < WORDS; ++i) {
        if (memcmp(a + i * WORD, b + i * WORD, WORD)) {
            if (out) {
                out[count].index = i;
                memcpy(out[count].value, b + i * WORD, WORD);
            }
            ++count;
        }
    }
    return count;
}

void replay_clear(SandLog **log) {
    if (*log) {
        for (unsigned i = 0; i < TRACK_TICKS; ++i) {
            free((*log)->slot[i].items);
        }
        free(*log);
        *log = NULL;
    }
}

// before is the state immediately preceding the oldest retained edit.
// Rebuild from it on the first new sample after a rewind. Merely browsing
// checkpoints never trims the live window.
static void restore(const SandLog *log, Journals *dst, uint64_t through) {
    *dst = log->before;
    for (uint64_t t = log->first; t <= through; ++t) {
        const Delta *d = &log->slot[t % TRACK_TICKS];
        apply(dst, d->items, d->count);
    }
}

static bool expanded(const LcScene *s) {
    const LcSandHistory *h = &s->sandHistory;
    unsigned n = s->sand.sequence;
    return h->recovery > 0 && h->sequence == n && h->count >= (n < LC_CONTACTS ? n : LC_CONTACTS);
}

static bool append(SandLog *log, uint64_t sample, const LcScene *s) {
    if (!log->first) {
        log->first = sample;
    } else if (sample <= log->last) {
        restore(log, &log->latest, sample - 1);
    } else if (sample - log->first == TRACK_TICKS) {
        const Delta *old = &log->slot[log->first++ % TRACK_TICKS];
        apply(&log->before, old->items, old->count);
    }
    log->last = sample;
    Journals now = {.objects = s->sandTracks, .bodies = s->bodyTracks, .extended = s->sandHistory};
    // The short queue is the suffix of a complete extended journal.
    if (!expanded(s)) {
        memcpy(now.contacts, s->sand.contacts, sizeof now.contacts);
    }
    Delta *d = &log->slot[sample % TRACK_TICKS];
    if (!memcmp(&log->latest, &now, sizeof now)) {
        d->count = 0;
        return true;
    }
    unsigned count = changes(&log->latest, &now, NULL);
    if (count > d->capacity) {
        Change *items = realloc(d->items, count * sizeof *items);
        if (!items) {
            return false;
        }
        d->items = items;
        d->capacity = count;
    }
    d->count = changes(&log->latest, &now, d->items);
    log->latest = now;
    return true;
}

void replay_record(ReplayFrame *dst, SandLog **log, uint64_t sample, const LcScene *s) {
    memcpy(dst->main, s, sizeof dst->main);
    memcpy(dst->floor, (const unsigned char *)s + offsetof(LcScene, scenery), sizeof dst->floor);
    memcpy(dst->lighting, (const unsigned char *)s + offsetof(LcScene, volumeTime), sizeof dst->lighting);
    dst->pose = s->falling || s->fragments || s->recovering;
    if (*log && (sample < (*log)->first || sample > (*log)->last + 1)) {
        replay_clear(log);
    }
    if (!*log) {
        if (!s->sand.width) {
            return;
        }
        *log = calloc(1, sizeof **log);
    }
    // An allocation failure drops only the optional sand history. The
    // next sample seeds a fresh window and gameplay continues.
    if (*log && !append(*log, sample, s)) {
        replay_clear(log);
    }
}

size_t replay_sand_bytes(const SandClip *clip) {
    return clip ? sizeof *clip + clip->end[HIGHLIGHT_TICKS - 1] * sizeof(Change) : 0;
}

bool replay_capture(const SandLog *log, uint64_t first, unsigned count, SandClip **out) {
    *out = NULL;
    if (!count || count > HIGHLIGHT_TICKS) {
        return false;
    }
    if (!log || first + count <= log->first) {
        return true;
    }
    if (first > log->last || count - 1 > log->last - first) {
        return false;
    }
    // A clip can begin before the game enabled sand. All those frames have
    // empty journals. The first retained frame also covers a late join.
    unsigned start = first < log->first ? (unsigned)(log->first - first) : 0;
    Journals base;
    restore(log, &base, first + start);
    static const Journals empty;
    unsigned total = changes(&empty, &base, NULL);
    for (unsigned i = start + 1; i < count; ++i) {
        total += log->slot[(first + i) % TRACK_TICKS].count;
    }
    if (!total) {
        return true;
    }
    SandClip *clip = malloc(sizeof *clip + total * sizeof(Change));
    if (!clip) {
        return false;
    }
    unsigned used = 0;
    for (unsigned i = 0; i < HIGHLIGHT_TICKS; ++i) {
        if (i == start) {
            used = changes(&empty, &base, clip->changes);
        } else if (i > start && i < count) {
            const Delta *d = &log->slot[(first + i) % TRACK_TICKS];
            if (d->count) {
                memcpy(clip->changes + used, d->items, d->count * sizeof(Change));
            }
            used += d->count;
        }
        clip->end[i] = used;
    }
    *out = clip;
    return true;
}

void replay_scene(LcScene *s, const ReplayFrame *frames, const SandClip *clip, unsigned index) {
    const ReplayFrame *src = frames + index;
    memcpy(s, src->main, sizeof src->main);
    memcpy((unsigned char *)s + offsetof(LcScene, scenery), src->floor, sizeof src->floor);
    memcpy((unsigned char *)s + offsetof(LcScene, volumeTime), src->lighting, sizeof src->lighting);
    Journals data = {0};
    if (clip) {
        apply(&data, clip->changes, clip->end[index]);
    }
    s->sandHistory = data.extended;
    s->sandTracks = data.objects;
    s->bodyTracks = data.bodies;
    if (expanded(s)) {
        unsigned n = s->sand.sequence;
        for (unsigned i = 1; i <= LC_CONTACTS && i <= n; ++i) {
            data.contacts[(n - i) % LC_CONTACTS] = data.extended.contacts[(n - i) % LC_LONG_CONTACTS];
        }
    }
    memcpy(s->sand.contacts, data.contacts, sizeof data.contacts);
}
