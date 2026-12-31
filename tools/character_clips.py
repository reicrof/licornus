"""Shared sprint, push and loss-of-balance performances."""
import math
from motion import SIDES, rotation, samples, smooth, add, mul, inverse, rotate, blend, cycle


def path(t, keys):
    """Cubic motion through timed landmarks. Zero velocity at reversals
    and holds keeps planted hands and shoes from sliding between keys.
    """
    if t <= keys[0][0]:
        return keys[0][1:]
    if t >= keys[-1][0]:
        return keys[-1][1:]
    i = next(k for k in range(len(keys)-1) if t <= keys[k+1][0])
    a, b = keys[i], keys[i+1]
    dt = b[0]-a[0]
    u = (t-a[0])/dt

    def tangent(k, j):
        if not k or k == len(keys)-1:
            return 0
        before, at, after = keys[k-1:k+2]
        incoming = (at[j]-before[j])/(at[0]-before[0])
        outgoing = (after[j]-at[j])/(after[0]-at[0])
        return 2*incoming*outgoing/(incoming+outgoing) if incoming*outgoing > 0 else 0

    return tuple(a[j]+smooth(u)*(b[j]-a[j]) +
                 dt*u*(1-u)*((1-u)*tangent(i, j)-u*tangent(i+1, j)) for j in range(1, len(a)))


def export(motion, write):
    def crawl(t):
        # Low alternating pull. The supporting palm stays on the floor as
        # the other hand reaches ahead. Counter-rotate the head to look up.
        p = dict(motion.hands['open'])
        a = math.tau*t
        motion.hips(p, .025*math.sin(a), .212-motion.rest['Hips'][1], 0,
                    82, 4*math.cos(a), 2*math.sin(a))
        p['Spine'] = rotation(-13, -4*math.cos(a))
        p['Chest'] = rotation(-11+2*math.cos(2*a), -5*math.sin(a))
        p['Neck'] = rotation(-33)
        p['Head'] = rotation(-24, 4*math.sin(a))
        for side, sign in SIDES:
            lift = max(0, sign*math.sin(a))**2
            reach = sign*math.cos(a)
            motion.reach(p, side+'Hand', (sign*(.28+.055*lift), .062+.108*lift, .4-.17*reach),
                         (sign*.55,.17,.07), rotation(0,-sign*78,0))
            p[side+'UpperLeg'] = rotation(-9+4*reach, 0, sign*(9+6*lift))
            p[side+'LowerLeg'] = rotation(21+6*lift)
            p[side+'Foot'] = rotation(-74)
        return p

    write('crawl', 1, samples(crawl))
    # Silhouette landmarks from naruto.mp4's side/front views, 0.00-0.50 s.
    # World thigh pitch, knee flexion and world foot pitch (degrees).
    # High knee -> forward reach -> compression -> push-off -> heel recovery.
    # Smooth interpolation preserves the reference's alignment without stepped poses.
    stride = ((-68,146,165), (-87,129,117), (-81,76,0), (-52,11,-50),
              (-75,89,0), (-22,94,25), (46,16,100), (53,17,114),
              (60,34,133), (61,56,169), (29,105,161), (-11,134,151))

    def tackle(t):
        p = dict(motion.hands['relaxed'])
        a = math.tau*t
        sway, bounce = math.cos(a), math.cos(2*a)
        # A curved forward body line: tilted pelvis, low chest, chin slightly down.
        motion.hips(p, x=.008*sway, pitch=32+1.5*bounce, yaw=2.5*sway, roll=1.2*sway)
        p['Spine'] = rotation(26-.7*bounce, -3.5*sway, -1.2*sway)
        p['Chest'] = rotation(17-.3*bounce, -2*sway, .4*sway)
        p['Neck'] = rotation(-46, 1.5*sway)
        p['Head'] = rotation(-10-.5*bounce, 1.5*sway, -.4*sway)
        feet = []
        for side, s in SIDES:
            phase = (t + (0 if s < 0 else .5)) % 1
            swing = math.sin(math.tau*phase-.35)
            p[side+'Shoulder'] = rotation(-2, 2*s*sway, -s*math.sin(a))
            # Nearly horizontal behind the shoulders, with a small outward spread.
            motion.arm(p, side, 21+2*swing, 5+1.5*math.sin(math.tau*phase-.65),
                       68, wrist=-2+math.sin(math.tau*phase-.9))
            motion.fingers(p, 'open', .35, side)
            thigh, knee, ankle = (cycle([row[j] for row in stride], phase) for j in range(3))
            thigh_world = rotation(thigh, 0, -s*2)
            p[side+'UpperLeg'] = mul(inverse(p['Hips']), thigh_world)
            p[side+'LowerLeg'] = rotation(max(0, knee))
            shin_world = mul(thigh_world, p[side+'LowerLeg'])
            foot_world = rotation(ankle, 0, -s)
            p[side+'Foot'] = mul(inverse(shin_world), foot_world)
            p[side+'Toes'] = rotation(-12*smooth((phase*12-4)/1.5)*(1-smooth((phase*12-6)/1.5)))
            # Compute ankle height from the real leg lengths. Contact is short;
            # between pushes both feet leave the ground, as in the reference.
            hip = rotate(p['Hips'], motion.nodes[side+'UpperLeg']['translation'])
            ankle_offset = add(add(hip, rotate(thigh_world, motion.nodes[side+'LowerLeg']['translation'])),
                               rotate(shin_world, motion.nodes[side+'Foot']['translation']))
            sole = motion.rest[side+'Foot'][1]
            toe = motion.nodes[side+'Toes']['translation'][2]
            bottom = min(rotate(foot_world, (0,-sole,z))[1] for z in (-toe*.35,toe))
            feet.append((-ankle_offset[1]-bottom, phase))
        # Reference hip rise, in metres relative to the heel-strike height.
        base = .610+cycle((.032,.050,.025,0,-.030,-.013)*2, t)
        for height, phase in feet:
            f = phase*12
            contact = smooth((f-2.65)/.35)*(1-smooth((f-5)/.65))
            base += (height-base)*contact
        root = p['@translation:Hips']
        p['@translation:Hips'] = (root[0], max(base, *(height for height,_ in feet)), root[2])
        return p

    neutral = motion.idle(0)
    rest_hands = {side: motion.joint(neutral, side+'Hand') for side, _ in SIDES}

    def step_leg(p, side, step, up, toe, spread):
        # Allow for the rounded tip of the shoe beyond the toe joint.
        roll = math.radians(max(0, toe))
        motion.grounded_leg(p, side, step, up+.077*math.sin(roll), toe, spread)

    def shove(t):
        # Standing push from shove.mp4, 2.5–3.5 s. Hit at 0.20 s, then
        # let the shoulders travel past contact before the elbows recoil.
        t *= .7
        if t <= 0 or t >= .7:
            return neutral
        p = dict(neutral)
        x, height, z, lean, turn, bank = path(t, (
            (0, -.004, .785, 0, 0, 0, 0),
            (.09, .033, .692, -.065, 8, 18, -4),
            (.14, .009, .687, .031, 16, 11, -2),
            (.20, -.034, .708, .154, 30, -3, 2),
            (.25, -.054, .69, .184, 33, -5, 3),
            (.34, -.039, .676, .129, 26, -6, 2),
            (.47, .015, .708, .043, 10, 7, -1),
            (.60, .018, .766, -.006, -2, 3, -1),
            (.70, -.004, .785, 0, 0, 0, 0)))
        motion.hips(p, x, height-motion.rest['Hips'][1], z, lean*.48, turn*.36, bank)
        lift, drive, brace = path(t, (
            (0, 0, 0, 0), (.105, 1, -.65, .36), (.20, .75, 1, 1), (.26, .44, .96, 1),
            (.40, .19, .05, .6), (.55, .06, -.23, .15), (.70, 0, 0, 0)))
        p['Spine'] = rotation(1.1+lean*.33, turn*.35, -.6*bank)
        p['Chest'] = rotation(-.7+lean*.19-3*lift, turn*.29, -.5*bank)
        p['Neck'] = rotation(-.3-lean*.44, -turn*.52)
        p['Head'] = rotation(-.2-lean*.46-7*drive, -turn*.43, bank*.45)

        step, up, toe = path(t, ((0, 0, 0, 0), (.07, .135, .063, -7), (.148, .32, 0, 0),
                                 (.407, .32, 0, 0), (.49, .208, .055, 14), (.61, 0, 0, 0), (.7, 0, 0, 0)))
        step_leg(p, 'Left', step, up, toe, -.21*step)
        back, up, toe = path(t, ((0, 0, 0, 0), (.137, 0, 0, 0), (.18, -.088, .018, 12),
                                 (.235, -.217, 0, 22), (.29, -.217, 0, 22),
                                 (.347, -.112, .032, 14), (.404, 0, 0, 0), (.7, 0, 0, 0)))
        step_leg(p, 'Right', back, up, toe, -.15*back)

        for side, sign in SIDES:
            # Pull the elbows back and open both palms before the burst.
            # A small lead on the right breaks symmetry without separating hits.
            age = t + sign*.004*math.sin(math.pi*t/.7)
            p[side+'Shoulder'] = rotation(-3*brace, -sign*17*drive, sign*(7*lift+4*drive))
            start, palm = rest_hands[side]
            width, y, reach, open_hand, spread = path(age, (
                (0, abs(start[0]), start[1], start[2], 0, 0),
                (.027, .265, .797, .121, .09, .21),
                (.059, .271, .93, .141, .28, .57),
                (.098, .224, 1.075, .108, .58, 1),
                (.130, .212, 1.099, .220, .83, .96),
                (.17, .190, 1.121, .602, .97, .73),
                (.20, .175, 1.115, .758, 1, .66),
                (.25, .177, 1.096, .796, 1, .55),
                (.32, .203, 1.012, .661, .93, .6),
                (.43, .23, .947, .353, .67, .45),
                (.56, .262, .798, .061, .21, .14),
                (.635, .266, .77, .027, .04, 0),
                (.70, abs(start[0]), start[1], start[2], 0, 0)))
            target = (sign*width+x*brace, y, reach)
            pole = (sign*(.35+.24*spread), .59+.18*spread, -.206+.44*drive)
            flat = rotation(0, -sign*90, sign*90)
            motion.reach(p, side+'Hand', target, pole, blend(palm, flat, open_hand))
            motion.fingers(p, 'open', open_hand, side)
        return p

    def stumble_leg(p, t, side, sign):
        left = sign < 0
        # Track the snagged toe until the feet leave the ground.
        if t < .45:
            if left:
                step, up, toe = path(t, ((0, 0, 0, 0), (.115, .141, .048, -5), (.208, .169, 0, 10),
                                          (.30, .176, .006, 31), (.445, -.038, .193, 74)))
            else:
                step, up, toe = path(t, ((0, 0, 0, 0), (.204, 0, 0, 0), (.30, .019, 0, 26),
                                          (.445, -.20, .213, 100)))
            step_leg(p, side, step, up, toe, sign*.025*smooth(t/.22))
        if t <= .30:
            return
        # Blend into world pitches for the thigh, shin and shoe as
        # the knees buckle and the trailing heel kicks up.
        airborne = smooth((t-.30)/.15)
        keys = ((.30, -38, 79, 40), (.42, 4, 103, 100), (.515, 19, 116, 129),
                (.67, 70, 126, 148), (.78, 72, 108, 135), (.93, 76, 95, 135)) if left else (
                (.30, 12, 77, 42), (.42, 38, 114, 114), (.55, 70, 145, 145),
                (.66, 83, 135, 160), (.77, 79, 96, 134), (.86, 77, 108, 141), (.975, 76, 95, 135))
        thigh, shin, foot = path(t, keys)
        hip = motion.joint(p, side+'UpperLeg')[0]
        length = -motion.nodes[side+'LowerLeg']['translation'][1]
        # Limit the bend using the knee radius and the rig’s thigh length.
        thigh = max(thigh, math.degrees(math.acos(min(1, (hip[1]-.083)/length))))
        thigh_q = rotation(thigh, -sign*(10 if left else 4), sign*4)
        shin_q = rotation(shin, -sign*(16 if left else 6))
        foot_q = rotation(foot, -sign*10)
        for bone, q in [('UpperLeg', mul(inverse(p['Hips']), thigh_q)),
                       ('LowerLeg', mul(inverse(thigh_q), shin_q)),
                       ('Foot', mul(inverse(shin_q), foot_q)), ('Toes', rotation())]:
            p[side+bone] = blend(p[side+bone], q, airborne)


    def stumble(t):
        if t <= 0:
            return neutral
        p = dict(neutral)
        # Miss the left step. Pitch over the trapped foot before the knee
        # buckles, then absorb the catch through the shoulders and hips.
        x, height, z, pitch, fold, yaw, bank = path(t, (
            (0, -.004, .785, 0, 0, 0, 0, 0),
            (.105, .023, .747, .023, 4, 3, -6, -4),
            (.21, -.013, .702, .083, 15, 9, 6, 3),
            (.325, -.065, .646, .129, 29, 14, 13, 7),
            (.44, -.066, .513, .184, 46, 12, 9, 5),
            (.54, -.017, .36, .241, 64, 12, -6, -4),
            (.607, .015, .244, .272, 75, 10, -8, -5),
            (.70, .021, .155, .295, 84.5, -1, 0, -2),
            (.793, .012, .171, .289, 85, -3, 4, 1),
            (.92, .013, .151, .297, 84.5, -2, 3, 0)))
        motion.hips(p, x, height-motion.rest['Hips'][1], z, pitch, yaw*.4, bank*.45)
        p['Spine'] = rotation(1.1+fold*.6, yaw*.29, bank*.3)
        p['Chest'] = rotation(-.7+fold*.4, yaw*.31, bank*.25)
        chin, look = path(t, ((0, 0, 0), (.21, 8, 3), (.38, -12, -9), (.55, -31, -4),
                              (.676, -10, 15), (.74, -14, 30), (.81, -25, 39), (.97, -8, 50)))
        p['Neck'] = rotation(-.3+chin*.58, -yaw*.55+look*.4)
        p['Head'] = rotation(-.2+chin*.42, -yaw*.34+look*.6, -bank*.5)
        head_x = motion.joint(p, 'Head')[0][0]
        for side, sign in SIDES:
            stumble_leg(p, t, side, sign)

            # Let the hands trail the tipping chest until the toes lift, then
            # throw both palms up together. Stagger only the catch.
            age = t + sign*.022*math.sin(math.pi*t)*smooth((t-.423)/.122)
            start, palm = rest_hands[side]
            width, y, reach, unfold, tilt = path(age, (
                (0, abs(start[0]), start[1], start[2], 0, 0),
                (.112, .367, .784, .155, 0, 0),
                (.23, .367, .721, .245, .03, 0),
                (.30, .33, .662, .355, .15, 0),
                (.345, .246, .681, .57, .56, 0),
                (.405, .142, .817, .83, 1, 20),
                (.445, .14, .725, .879, 1, 35),
                (.482, .155, .531, .895, 1, 57),
                (.52, .17, .323, .888, 1, 72),
                (.59, .211, .045, .872, 1, 90)))
            plant = smooth((age-.40)/.19)
            p[side+'Shoulder'] = rotation(-5*unfold, -sign*14*unfold, sign*7*unfold)
            center = (x+(head_x-x)*smooth((t-.30)/.10))*(1-plant)
            # Let the wrists follow the shoulder tilt while the arms hang.
            y += sign*.0035*bank*(1-unfold)
            target = (center+sign*width, y, reach+.01*sign*plant)
            pole = (center+sign*(.38+.10*unfold), .59-.286*plant, -.11+.53*plant)
            guard = mul(rotation(tilt), rotation(0, -sign*90, sign*90))
            guard = blend(guard, rotation(0, -sign*78, 0), plant)
            motion.reach(p, side+'Hand', target, pole, blend(palm, guard, unfold))
            motion.fingers(p, 'open', unfold, side)
        return p

    # Align with the GLB preview's 30 Hz bake while keeping smooth subframes.
    write('tackle', .5, samples(tackle, 46))
    write('shove', .7, samples(shove,43))
    write('stumble', 1, samples(stumble,46))
