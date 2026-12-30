#pragma once
// Fly to a teammate's load when they need hands. Claim lower priority jobs
// independently so all workers do not pursue the same one-point mushroom.
static int objective(const Garden *g, const Player *p) {
    int winner = -1, side = p->team;
    float best = -1.e5f;
    const Player *king = g->p + g->king[side];
    for (int k = 0; k < COUNT; k++) {
        const Prize *o = g->item + k;
        if (o->delivered || (k == p->avoid && g->tick < p->until)) {
            continue;
        }
        float d = lc_dist(p->pos, o->pos);
        float score = 1.6f * value(o) - d + (p->goal == k ? 3 : 0);
        if (p->king) {
            if (gold(o)) {
                continue;
            }
            if (o->owner == side) {
                score += 10;
            }
            if (o->owner == 1 - side) {
                score -= 26;
            }
            score += o->ticks * .04f;
            if (home(o->pos, side)) {
                score += 14;
            }
        } else {
            int have = o->count[side], rivals = o->count[1 - side];
            if (home(o->pos, side) && !rivals) {
                continue;
            }
            int need = required(g, o);
            if (rivals >= need) {
                need = rivals + 1;
            }
            int assigned = have;
            for (int i = 1; i < g->n; i++) {
                const Player *other = g->p + i;
                if (other != p && !other->king && other->team == side && other->load < 0 &&
                    other->goal == k) {
                    assigned++;
                }
            }
            // In a three-person team one absent worker can strand every heavy load.
            // An idle human can join it, but keep the other worker active meanwhile.
            if (!have && need > 1 && g->p->team == side && !g->p->king && g->p->load < 0 &&
                (int)g->teams.size[side] <= need + 1 && !g->p->input.x && !g->p->input.z &&
                lc_dist(g->p->pos, o->pos) > 5) {
                score -= 50;
            }
            if (have >= need || need >= (int)g->teams.size[side]) {
                continue;
            }
            if (assigned >= need) {
                score -= 19;
            }
            if (have > 0) {
                score += 21;
            }
            if (rivals) {
                score += d < 8 ? 6 : -9;
            }
            if (gold(o)) {
                score += 26;
            } else if (king->touch == k || o->active) {
                score += 17;
            } else {
                score -= .38f * lc_dist(king->pos, o->pos);
            }
            if (g->p->load == k && g->p->team == side) {
                score += 48;
            }
        }
        if (score > best) {
            best = score;
            winner = k;
        }
    }
    return winner;
}
static V navigate(V at, V goal) {
    // Enter the central bridge before crossing either stream.
    for (int side = -1; side <= 1; side += 2) {
        float bank = 4.8f * scale * side;
        if ((at.z - bank) * (goal.z - bank) < 0 || fabsf(at.z - bank) < .9f * scale) {
            if (fabsf(at.x) >= 2.82f * scale) {
                goal = (V){0, at.z};
            } else {
                goal = (V){lc_clamp(goal.x, -6, 6), goal.z};
            }
            break;
        }
    }
    return lc_limit(lc_mul(lc_sub(goal, at), 3), 1);
}
static void bot(Garden *g, LcRound *r, int i) {
    Player *p = g->p + i;
    p->input = (V){0};
    if (g->tick < 18 + 3 * i) {
        return;
    }
    if (p->load >= 0) {
        Prize *o = g->item + p->load;
        V goal = base(p->team);
        if (!gold(o)) {
            // Take it past Midas on the way back, then wait within reach.
            V king = g->p[g->king[p->team]].pos;
            if (lc_dist(king, goal) < lc_dist(o->pos, goal) + 9 || lc_dist(king, o->pos) < 8) {
                goal = king;
            }
        }
        if (gold(o) || lc_dist(goal, o->pos) > 1.85f) {
            p->input = lc_direction(lc_sub(goal, o->pos));
        }
        if (o->owner != p->team || rate(g, o) < .02f) {
            p->waiting++;
        } else {
            p->waiting = 0;
        }
        if (p->waiting > 190 + i * 13 || (home(o->pos, p->team) && !gold(o) && o->owner == p->team)) {
            p->avoid = p->load;
            p->until = g->tick + 190;
            interact(g, r, i, true);
            p->goal = -1;
        }
        return;
    }
    if (p->king && reachable(g, p)) {
        return;
    }
    if (p->goal < 0 || g->item[p->goal].delivered || g->tick >= p->decide) {
        p->goal = objective(g, p);
        p->decide = g->tick + 13 + i;
    }
    if (p->goal < 0) {
        return;
    }
    Prize *o = g->item + p->goal;
    float d = lc_dist(p->pos, o->pos);
    if (nearest(g, p) == p->goal && d <= 2.0f + radius(o)) {
        interact(g, r, i, true);
        return;
    }
    p->input = p->king ? navigate(p->pos, o->pos) : lc_limit(lc_mul(lc_sub(o->pos, p->pos), 4), 1);
}
