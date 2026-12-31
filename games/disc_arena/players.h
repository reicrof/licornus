#pragma once
enum { GUARD_DISC = 1 << 12, ROLL_LEFT = 1 << 13, ROLL_RIGHT = 1 << 14, NEXT = 1 << 15 };
static void bindings(const LcPregameContext *ctx, LcBindings *keys) {
    (void)ctx;
    lc_bind_movement(keys);
    lc_bind(keys, "jump", ACTION, LC_KEY_SPACE, 0);
    lc_bind(keys, "roll_l", ROLL_LEFT, 'Q', 0);
    lc_bind(keys, "roll_r", ROLL_RIGHT, 'E', 0);
    lc_bind(keys, "run", SPRINT, LC_KEY_SHIFT, 0);
    lc_bind(keys, "fire", THROW, LC_KEY_MOUSE_LEFT, 0);
    lc_bind(keys, "pull", RECALL, LC_KEY_MOUSE_RIGHT, 0);
    lc_bind(keys, "shield", GUARD_DISC, LC_KEY_MOUSE_MIDDLE, LC_KEY_CONTROL)->keys[2] = 'C';
    lc_bind(keys, "next", NEXT, LC_KEY_TAB, 0);
}
static Intent human(const Runner *p, const LcRound *r) {
    LcInput input = lc_input(r);
    input.yaw += p->baseYaw;
    LcIntent m = lc_player_intent(input);
    return (Intent){.move = lc_limit((LcXZ){m.x, -m.d}, 1),
                    .yaw = input.yaw,
                    .pitch = lc_clamp(r->aimY - LC_PI / 12, -65 * LC_PI / 180, 55 * LC_PI / 180),
                    .jump = m.jump,
                    .sprint = m.sprint,
                    .charge = r->held & THROW,
                    .fire = r->released & THROW,
                    .guard = r->held & GUARD_DISC,
                    .pull = r->held & RECALL,
                    .roll = !!(r->pressed & ROLL_RIGHT) - !!(r->pressed & ROLL_LEFT)};
}
static Intent bot(const Arena *a, const LcRound *r, unsigned i) {
    const Runner *p = a->runner + i;
    Intent c = {.yaw = p->yaw};
    if (r->practice) {
        return c;
    }
    const Runner *target = NULL;
    float best = 100;
    for (unsigned j = 0; j < r->count; j++) {
        const Runner *other = a->runner + j;
        if (j == i || other->dead) {
            continue;
        }
        float d = lc_vlength(lc_vsub(other->p, p->p));
        if (other->protect) {
            d += 15;
        }
        if (!sight(middle(p), middle(other), .25f)) {
            d += 9;
        }
        if (d < best) {
            target = other;
            best = d;
        }
    }
    if (!target) {
        return c;
    }
    unsigned clock = r->tick + 271 * i;
    LcVec to = lc_vsub(middle(target), middle(p));
    float d = lc_vlength(to);
    float aimTime = fminf(.48f, d / 23);
    LcXZ lead = lc_add(lc_xz(to), lc_mul(target->speed, aimTime));
    c.yaw = atan2f(lead.x, -lead.z) + sinf(clock * .032f) * (.022f + .006f * i);
    c.pitch = atan2f(to.y - .21f + target->vy * aimTime, d);
    bool open = sight(hand(p), middle(target), .32f);
    LcXZ toward = forward(c.yaw), strafe = lc_mul(right_of(c.yaw), clock % 220 < 110 ? -1 : 1);
    c.sprint = d > 10;
    c.move = lc_limit(lc_add(lc_mul(toward, d > 7   ? 1
                                            : d < 3 ? -1
                                                    : .1f),
                             lc_mul(strafe, open ? .63f : .27f)),
                      1);
    if (!open && clock % 270 < 120) {
        c.move = lc_direction(lc_mul(lc_xz(p->p), -1));
    }
    if (!walkable(lc_add(lc_xz(p->p), lc_mul(c.move, .52f)), p->p.y)) {
        c.jump = p->grounded || (!p->flipped && p->vy < .6f);
        if (!open && clock % 180 >= 100) {
            c.move = strafe;
        }
    }
    const Disc *disc = &p->disc;
    if (disc->stage == HELD) {
        float desired = .065f + (i % 5) * .046f + fminf(.35f, d * .01f);
        c.fire = p->charging && ((open && p->charge >= desired) || p->charge > .72f);
        c.charge = !c.fire && r->tick > 20 + i * 4;
    } else {
        c.pull = disc->age > 40 && !disc->locked;
        if (disc->blocked || disc->stage == REST) {
            c.move = lc_direction(lc_xz(lc_vsub(disc->p, p->p)));
        }
    }
    for (unsigned j = 0; j < r->count; j++) {
        const Disc *incoming = &a->runner[j].disc;
        if (j == i || incoming->stage != AIR) {
            continue;
        }
        LcVec threat = lc_vsub(middle(p), incoming->p);
        if (lc_vlength(threat) > 10 || lc_vdot(lc_vunit(threat), lc_vunit(incoming->v)) < .96f) {
            continue;
        }
        if ((clock / 90 + i) % 3) {
            c.guard = true;
            c.yaw = atan2f(-threat.x, threat.z);
            c.pitch = atan2f(-threat.y, lc_length(lc_xz(threat)));
            c.fire = false;
            c.charge = p->charging;
        } else if (!p->rollWait) {
            c.roll = clock % 2 ? 1 : -1;
        }
        break;
    }
    return c;
}
static void acrobatics(Runner *p, Intent in, float dt) {
    if (p->grounded) {
        p->flipped = false;
        if (++p->groundTicks >= 4) {
            p->rolled = false;
        }
    } else {
        p->groundTicks = 0;
    }
    if (p->rollWait) {
        p->rollWait--;
    }
    if (p->flip) {
        p->flip--;
    }
    bool ending = p->roll == 1;
    if (p->roll) {
        p->roll--;
    }
    int roll = in.roll;
    if (in.jump) {
        p->buffered = 0;
    }
    if (ending && p->buffered) {
        roll = p->buffered;
        p->buffered = 0;
    }
    if (roll && p->roll && p->roll <= 11) {
        p->buffered = roll;
    }
    if (roll && !in.jump && !p->roll && (!p->rollWait || ending) && (p->grounded || !p->rolled)) {
        p->roll = ROLL;
        p->rollSign = roll;
        p->rollWait = 54;
        p->flip = 0;
        if (p->grounded) {
            p->vy = sqrtf(10);
        } else {
            p->rolled = true;
        }
        p->grounded = false;
    }
    float speed = in.sprint ? 8 : 5;
    LcXZ wanted = lc_mul(in.move, speed);
    if (p->roll) {
        p->speed = lc_mul(right_of(p->yaw), 10 * p->rollSign);
    } else if (p->grounded || ending) {
        p->speed = wanted;
    } else {
        p->speed = lc_add(p->speed, lc_limit(lc_sub(wanted, p->speed), speed * dt));
    }
    if (in.jump && (p->grounded || !p->flipped)) {
        if (!p->grounded) {
            p->flipped = true;
            p->flip = FLIP;
        }
        if (p->roll) {
            p->speed = wanted;
        }
        p->roll = 0;
        p->grounded = false;
        p->vy = sqrtf(40);
    } else if (!p->grounded) {
        p->vy -= 20 * dt;
    }
    float y = p->p.y;
    LcXZ xz = move_xz(lc_xz(p->p), lc_mul(p->speed, dt), fmaxf(y, y + p->vy * dt));
    float floor = support(xz, fmaxf(y, y + p->vy * dt));
    p->p = lc_xyz(xz, y + p->vy * dt);
    p->grounded = p->vy <= 0 && p->p.y <= floor + .002f;
    if (p->grounded) {
        p->vy = 0;
        p->p.y = floor;
        p->flip = 0;
    }
}
static void separate(Arena *a, unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        for (unsigned j = 0; j < i; j++) {
            Runner *p = a->runner + i, *q = a->runner + j;
            float gap = fmaxf(0, fabsf(p->p.y - q->p.y) - 1.16f);
            LcXZ delta = lc_sub(lc_xz(p->p), lc_xz(q->p));
            float len = lc_length(delta);
            if (p->dead || q->dead || hypotf(len, gap) >= .64f) {
                continue;
            }
            LcXZ push = lc_mul(len < .001f ? (LcXZ){1, 0} : lc_direction(delta),
                               .5f * (sqrtf(.64f * .64f - gap * gap) - len));
            p->p = lc_xyz(move_xz(lc_xz(p->p), push, p->p.y), p->p.y);
            q->p = lc_xyz(move_xz(lc_xz(q->p), lc_mul(push, -1), q->p.y), q->p.y);
        }
    }
}
static void equipment(Runner *p, Intent c, LcRound *r, unsigned i) {
    if (p->guard || !p->shield) {
        p->battery = lc_ion_battery(p->battery, p->guard, r->dt);
    }
    if (!c.guard) {
        p->exhausted = false;
    }
    if (p->battery <= .00001f) {
        p->exhausted = true;
    }
    if (p->thrown) {
        p->thrown--;
    }
    if (p->flash) {
        p->flash--;
    }
    if (p->protect) {
        p->protect--;
    }
    if (p->disc.stage == HELD && !p->committed) {
        if (c.fire && (p->charging || i || r->pressed & THROW)) {
            p->committed = true;
            p->charging = false;
            if (p->shield) {
                p->shield = 12;
                p->guard = false;
                return;
            }
        } else if (c.charge) {
            if (!p->charging && !i) {
                lc_sound(r, "charge");
            }
            if (!i && p->charge < 1 && p->charge + r->dt / 5 >= 1) {
                lc_sound(r, "charged");
            }
            p->charging = true;
            p->charge = lc_ion_charge(p->charge, r->dt);
        } else {
            p->charging = false;
            p->charge = 0;
        }
    }
    bool up = c.guard && !p->exhausted && !p->thrown && !p->committed;
    if (up && p->shield < 12) {
        p->shield++;
    } else if (!up && p->shield) {
        p->shield--;
    }
    p->guard = up && p->shield == 12;
}
