"""Authored, contact-led get-ups for the shared humanoid.

Only performance targets live here. Bone lengths, hierarchy and hand poses come
from the exported character. Tracks remain independent of the character asset.
"""
from math import radians, degrees, sin, cos, sqrt, atan2, pi
from motion import SIDES, rotation, samples, blend, smooth, mul, rotate, inverse
from character_clips import path

RISE_SECONDS = 2.1


def export(motion, write):
    neutral = motion.idle(0)
    feet = {side: motion.joint(neutral, side+'Foot')[0] for side, _ in SIDES}
    hands = {side: motion.joint(neutral, side+'Hand') for side, _ in SIDES}

    def finish(p, t):
        # Meet the exact shared neutral posture without a last-frame correction.
        w = smooth((t-.96)/.04)
        for key, value in neutral.items():
            current = p.get(key, value)
            p[key] = tuple(a+(b-a)*w for a, b in zip(current, value)) if key.startswith('@') else blend(current, value, w)
        return p

    def body(p, t, rows):
        x, y, z, pitch, turn, bank = path(t, rows)
        motion.hips(p, x, y-motion.rest['Hips'][1], z, pitch, turn, bank)
        # Head anticipates the lift, then settles as the hips rise underneath it.
        effort = path(t, ((0, 0), (.25, 1), (.65, .7), (1, 0)))[0]
        p['Spine'] = rotation(4*effort, -turn*.10, -bank*.25)
        p['Chest'] = rotation(-3*effort, -turn*.08, -bank*.2)
        gaze = -sin(radians(pitch))*effort
        p['Neck'] = rotation(12*gaze, -turn*.14)
        p['Head'] = rotation(8*gaze, -turn*.12)
        for side, sign in SIDES:
            p[side+'Shoulder'] = rotation(-4*effort, sign*5*effort, sign*3*effort)

    def foot(p, t, side, rows, pitch_rows, knee=.22, kneeling=0, pole_rows=None):
        target = path(t, rows)
        pitch = path(t, pitch_rows)[0]
        sign = -1 if side == 'Left' else 1
        hip = motion.joint(p, side+'UpperLeg')[0]
        # A continuous world-space knee pole keeps the bend on the same side
        # while the pelvis rolls from lying to kneeling.
        pole = path(t, pole_rows) if pole_rows else (sign*knee, max(.35, hip[1]-.05), .55)
        # A folded shin can support the body on the knee and toes while the
        # other foot steps forward. Derive both link lengths from the rig.
        sole = motion.rest[side+'Foot'][1]
        toe = motion.nodes[side+'Toes']['translation'][2]
        bottom = min(rotate(rotation(pitch), (0, -sole, z))[1] for z in (-toe*.35, toe))
        # The physical foot box must clear the floor too when resting on toes.
        angle = radians(pitch)
        collider = -.055*cos(angle)-.05*sin(angle)-.0425*abs(cos(angle))-.10*abs(sin(angle))
        bottom = min(bottom, collider)
        target = (target[0], max(target[1], -bottom), target[2])
        thigh_reference = p[side+'UpperLeg']
        motion.reach(p, side+'Foot', target, pole, rotation(pitch))
        if kneeling:
            knee_at = motion.joint(p, side+'LowerLeg')[0]
            ankle = motion.joint(p, side+'Foot')[0]
            thigh = motion.nodes[side+'LowerLeg']['translation']
            shin = motion.nodes[side+'Foot']['translation']
            thigh2, shin2 = sum(v*v for v in thigh), sum(v*v for v in shin)
            # Guide the knee down on its constant-length arc. Interpolating an
            # IK pole through the hip/ankle line can flip it through the floor.
            low = max(.08, hip[1]-sqrt(thigh2)+.002)
            knee_y = knee_at[1]+(low-knee_at[1])*kneeling
            angle = atan2(knee_at[0]-hip[0], knee_at[2]-hip[2])*(1-kneeling)
            radius = sqrt(max(0, thigh2-(knee_y-hip[1])**2))
            knee_at = (hip[0]+radius*sin(angle), knee_y, hip[2]+radius*cos(angle))
            ankle_y = ankle[1]+(-bottom-ankle[1])*kneeling
            old_knee = motion.joint(p, side+'LowerLeg')[0]
            angle = atan2(ankle[0]-old_knee[0], ankle[2]-old_knee[2])
            angle += atan2(sin(pi-angle), cos(pi-angle))*kneeling
            radius = sqrt(max(0, shin2-(ankle_y-knee_y)**2))
            ankle = (knee_at[0]+radius*sin(angle), ankle_y, knee_at[2]+radius*cos(angle))
            # Re-solve from the original frame so the first pass cannot add knee twist.
            p[side+'UpperLeg'] = thigh_reference
            motion.reach(p, side+'Foot', ankle, knee_at, rotation(pitch))
        p[side+'Toes'] = rotation(-max(0, pitch)*.45)

    def hand(p, t, side, rows, swing_at, *, release=None, splay=0):
        sign = -1 if side == 'Left' else 1
        age = t-swing_at
        swing_weight = smooth(age/.21)
        if swing_weight < 1:
            # Only a supporting palm needs to stay flat. Let the free hand
            # follow the forearm from the start, even while it crosses the body.
            shoulder = motion.joint(p, side+'UpperArm')[0]
            if release is None:
                pole = (sign*.6, shoulder[1]+.15, shoulder[2]+.08)
                relax = 1
            else:
                # Let the palm clear the floor before turning the fingers down.
                pull = smooth((t-release)/.10)
                relax = smooth((t-release-.01)/.115)
                pole = (sign*.6, max(.16, shoulder[1]-.10), shoulder[2]-.12-.28*pull)
            flat = rotation(0, -sign*(80-splay), 0)
            hand_bone = side+'Hand'
            motion.reach(p, hand_bone, path(t, rows), pole, flat)
            p[hand_bone] = blend(p[hand_bone], neutral[hand_bone], relax)
            motion.fingers(p, 'open', 1-relax, side)

        if swing_weight > 0:
            # Once clear of the knee, cancel the shoulder's forward lean
            # and let the arm swing past the hip before it settles.
            swing, bend, spread, wrist = path(age, (
                (0, -17, 50, 59, 10), (.11, -7, 38, 61, 8),
                (.22, 9, 23, 59, 6), (.32, 16, 14, 63, 1),
                (.44, -5, 20, 65, -4), (.55, -7, 15, 76, 0)))
            up = rotate(motion.joint(p, side+'Shoulder')[1], (0, 1, 0))
            arm = {}
            motion.swing_arm(arm, side, swing, bend, spread,
                             pitch=degrees(atan2(up[2], up[1])), wrist=(0, wrist, -13*(1-smooth((age-.38)/.16))))
            for joint, q in arm.items():
                p[joint] = blend(p[joint], q, swing_weight)

    def stomach(t):
        # Push onto hands and knees, bring the left foot under the chest,
        # then transfer off the hands before lifting the supporting knee.
        p = dict(neutral)
        body(p, t, (
            (0, 0, .17, 0, 85, 0, 0), (.13, 0, .18, -.02, 80, -2, -1),
            (.28, -.015, .28, -.10, 78, -3, -2), (.44, -.03, .32, -.08, 82, -3, -3),
            (.55, -.035, .36, -.045, 57, -3, -3), (.68, -.035, .48, .015, 32, -2, -2),
            (.80, -.025, .64, .025, 17, -1, -2), (.89, .015, .745, .01, 5, 0, 1),
            (1, 0, .785, 0, 0, 0, 0)))
        for side, sign in SIDES:
            x, y, z = feet[side]
            # In a deep tuck the thigh points opposite the pitched pelvis.
            # Solve from world down to avoid a twist flip at the knee.
            p[side+'UpperLeg'] = inverse(p['Hips'])
            if side == 'Left':
                rows = ((0, x, .14, -.636), (.15, x-.025, .21, -.54),
                        (.25, x-.20, .22, -.32), (.32, x-.31, .20, -.12),
                        (.37, x-.22, .17, .07), (.44, x-.04, y, .16), (.80, x-.04, y, .16),
                        (.875, x, y+.06, .075), (.95, x, y, z), (1, x, y, z))
                pitches = ((0, 136), (.17, 105), (.25, 65), (.37, 8), (.44, 0), (1, 0))
                pole = ((0, -.30, .25, .10), (.20, -.50, .40, .10),
                        (.30, -.50, .65, .20), (.45, -.40, .55, .50),
                        (.70, -.22, .45, .55), (1, -.22, .75, .55))
                foot(p, t, side, rows, pitches, pole_rows=pole)
            else:
                rows = ((0, x, .14, -.636), (.25, x+.02, .13, -.37),
                        (.53, x+.025, .13, -.29), (.66, x+.035, .23, -.17),
                        (.77, x, y, z), (1, x, y, z))
                pitches = ((0, 136), (.22, 105), (.53, 105), (.66, 40), (.77, 0), (1, 0))
                kneeling = smooth(t/.32)*(1-smooth((t-.51)/.13))
                foot(p, t, side, rows, pitches, kneeling=kneeling)
            end = hands[side][0]
            release = .43 if side == 'Left' else .46
            rows = ((0, sign*.25, .047, .415), (release, sign*.25, .047, .415),
                    (.60, sign*.41, .43, .31), (.76, sign*.37, .65, .15),
                    (.90, sign*.33, .75, .07), (1, *end))
            hand(p, t, side, rows, swing_at=.50+sign*.012, release=release)
        return finish(p, t)

    def back(t):
        # Curl straight up from the back. Draw both heels in, push off both
        # hands and swing the arms over the knees to balance the deep squat.
        p = dict(neutral)
        body(p, t, (
            (0, 0, .16, -.05, -90, 0, 0), (.075, 0, .163, -.05, -88, 0, 0),
            (.195, -.003, .173, -.067, -72, -2, 0), (.34, -.008, .176, -.07, -60, -3, 1),
            (.43, -.006, .184, -.05, -16, -1, 0), (.54, -.01, .25, .015, 24, 2, -1),
            (.63, -.025, .35, .055, 37, 2, -2), (.77, -.035, .61, .04, 19, 1, -2),
            (.89, .02, .75, .012, 4, 0, 1), (1, 0, .785, 0, 0, 0, 0)))
        curl, chin = path(t, ((0, 0, 0), (.12, 5, 24), (.29, 14, 32),
                                     (.44, 20, 6), (.58, 7, -8), (.71, 1, -3), (.87, 0, 0)))
        for bone, angle in (('Spine', .6*curl), ('Chest', .4*curl), ('Neck', .45*chin), ('Head', .55*chin)):
            p[bone] = mul(p[bone], rotation(angle))
        # Make room for the hips between the knees in the low squat.
        knee = .22+.113*smooth((t-.24)/.14)*(1-smooth((t-.55)/.21))
        for side, sign in SIDES:
            x, y, z = feet[side]
            # Keep the left foot down while the right steps back; only then
            # move the left foot into the neutral stance.
            lift, apex, land = (.80, .875, .95) if side == 'Left' else (.66, .72, .78)
            rows = ((0, x, .11, .60), (.125, x+sign*.02, .149, .49),
                    (.22, x+sign*.045, .154, .32), (.34, x+sign*.062, y, .15),
                    (lift, x+sign*.062, y, .15), (apex, x+sign*.025, y+.065, .07),
                    (land, x, y, z), (1, x, y, z))
            pitches = ((0, -85), (.135, -50), (.27, -13), (.34, 0), (1, 0))
            foot(p, t, side, rows, pitches, knee)
            end = hands[side][0]
            rows = ((0, sign*.368, .055, -.115), (.14, sign*.355, .047, -.316),
                    (.34, sign*.355, .047, -.316), (.44, sign*.415, .276, -.116),
                    (.505, sign*.411, .403, .17), (.61, sign*.29, .577, .535),
                    (.68, sign*.27, .66, .568), (.77, sign*.25, .823, .443),
                    (.88, sign*.341, .751, .207), (1, *end))
            hand(p, t, side, rows, swing_at=.518+sign*.012, release=.34,
                 splay=16*(1-smooth((t-.33)/.18)))
        return finish(p, t)

    def left(t):
        p = dict(neutral)
        body(p, t, (
            (0, 0, .196, 0, -88, -90, 0), (.13, -.02, .20, -.01, -75, -87, -3),
            (.27, -.05, .22, -.03, -62, -76, -4), (.35, -.065, .25, -.035, -49, -66, -5),
            (.48, -.06, .34, -.02, -3, -32, -5), (.62, -.045, .43, .01, 24, -10, -3),
            (.78, -.025, .62, .02, 17, -2, -2), (.89, .015, .745, .01, 5, 0, 1),
            (1, 0, .785, 0, 0, 0, 0)))
        turn = 1-smooth(t/.34)
        p['Spine'] = mul(p['Spine'], rotation(0, 14*turn))
        p['Chest'] = mul(p['Chest'], rotation(0, 16*turn))
        for side, sign in SIDES:
            x, y, z = feet[side]
            if side == 'Left':
                rows = ((0, -.04, .132, .53), (.12, -.06, .17, .42),
                        (.23, x-.065, .22, .25), (.32, x-.04, y, .16),
                        (.80, x-.04, y, .16), (.875, x, y+.06, .075),
                        (.95, x, y, z), (1, x, y, z))
                pitches = ((0, -65), (.20, -20), (.32, 0), (1, 0))
                foot(p, t, side, rows, pitches, knee=.28)
            else:
                rows = ((0, .10, .18, .40), (.17, .16, .24, .24),
                        (.34, x+.04, .16, -.20), (.52, x+.04, .13, -.29),
                        (.65, x+.03, .23, -.17), (.77, x, y, z), (1, x, y, z))
                pitches = ((0, -65), (.20, -5), (.38, 105), (.52, 105), (.65, 40), (.77, 0), (1, 0))
                kneeling = smooth((t-.26)/.18)*(1-smooth((t-.51)/.12))
                foot(p, t, side, rows, pitches, kneeling=kneeling)
            end = hands[side][0]
            if side == 'Left':
                rows = ((0, -.345, .047, -.31), (.34, -.345, .047, -.31),
                        (.46, -.46, .28, -.12), (.59, -.46, .48, .12),
                        (.75, -.39, .65, .16), (.90, -.33, .75, .07), (1, *end))
                hand(p, t, side, rows, swing_at=.44, release=.34,
                     splay=15*(1-smooth((t-.34)/.14)))
            else:
                rows = ((0, -.226, .265, -.215), (.13, -.245, .437, -.112),
                        (.21, -.19, .538, -.025),
                        (.28, -.11, .563, .079), (.38, .055, .568, .20),
                        (.46, .21, .522, .285), (.55, .35, .462, .316),
                        (.66, .37, .53, .20))
                hand(p, t, side, rows, swing_at=.43)
        return finish(p, t)

    def right(t):
        result = {}
        for key, value in left(t).items():
            name = key.replace('Left', '#').replace('Right', 'Left').replace('#', 'Right')
            result[name] = (-value[0], *value[1:]) if key.startswith('@') else (value[0], -value[1], -value[2], value[3])
        return finish(result, t)

    for name, pose in [('stomach', stomach), ('back', back), ('side_l', left), ('side_r', right)]:
        write('recover_'+name, RISE_SECONDS, samples(pose, 48))
