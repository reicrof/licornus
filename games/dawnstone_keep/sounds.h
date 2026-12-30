// Presentation choices use a separate stream so changing a take cannot change the race.
typedef struct {
    LcCues out;
    unsigned seed, lastRed, lastGreen, redDeaths;
    float nextLaser, nextImpact, nextFall, reaction, nextReaction, redCallEnd;
} RaceAudio;

static void announce_light(RaceAudio *a, bool red, float delay) {
    static const char *const lights[2][3] = {{"green", "green2", "green3"}, {"red", "red2", "red3"}};
    unsigned *last = red ? &a->lastRed : &a->lastGreen;
    unsigned take = lc_take(&a->seed, last, 3);
    lc_cue(&a->out, lights[red][take], LC_ANNOUNCEMENT, delay);
}

static void penalty_audio(RaceAudio *a, LcRound *r, bool laser, bool red) {
    // One shot and one impact per burst, even when the whole pack is caught.
    if (laser && lc_cooldown(&a->nextLaser, r->time, .065f)) {
        lc_sound(r, "laser");
    }
    if (lc_cooldown(&a->nextImpact, r->time, .065f)) {
        lc_sound(r, "impact");
    }
    if (red && ++a->redDeaths == 5) {
        a->reaction = 0;
        lc_cue(&a->out, "streak", LC_ANNOUNCEMENT, fmaxf(0, a->redCallEnd - r->time));
    } else if (r->time >= a->nextReaction && (!red || a->redDeaths < 5)) {
        a->reaction = fmaxf(r->time + .25f, a->redCallEnd);
        a->nextReaction = r->time + .5f;
    }
}

static void finish_audio(RaceAudio *a, bool crossed) {
    a->out.count = 0;
    if (crossed) {
        lc_cue(&a->out, "finale", LC_ANNOUNCEMENT, 0);
        lc_cue(&a->out, "blast", LC_EFFECT, 1);
        lc_cue(&a->out, "impact", LC_EFFECT, 1);
    } else {
        lc_cue(&a->out, "defeat", LC_ANNOUNCEMENT, 0);
        lc_cue(&a->out, "laugh", LC_ANNOUNCEMENT, 1.30f);
    }
}

static void intro_audio(LcCues *out, const LcRound *r) {
    int tick = (int)roundf((r->time + 10) / r->dt);
    if (!tick) {
        lc_cue(out, "intro", LC_ANNOUNCEMENT, 0);
        lc_cue(out, "charge", LC_EFFECT, 0);
        lc_cue(out, "laser", LC_EFFECT, .35f);
        lc_cue(out, "impact", LC_EFFECT, .35f);
        lc_cue(out, "armed", LC_EFFECT, .2f);
    } else if (tick == (int)roundf(4 / r->dt)) {
        lc_cue(out, "taunt", LC_ANNOUNCEMENT, 0);
        lc_cue(out, "off", LC_EFFECT, 1.16f);
    } else if (tick == (int)roundf(6.05f / r->dt)) {
        lc_cue(out, "flip", LC_ANNOUNCEMENT, 0);
        for (int j = 0; j < 5; j++) {
            lc_cue(out, "beep", LC_EFFECT, .5f * j);
        }
    } else if (tick == (int)roundf(8.96f / r->dt)) {
        lc_cue(out, "blast", LC_EFFECT, 0);
    }
}
