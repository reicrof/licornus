"""Shared sprint, push and loss-of-balance performances."""
import math
from motion import SIDES, curve, rotation, samples, smooth, add, mul, inverse, rotate, scale, blend, cycle


def export(motion, write):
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

    def shove(t):
        neutral = motion.idle(0)
        p = dict(neutral)
        wind = curve(t,[(0,0),(.12,1),(.29,0),(1,0)])
        drive = curve(t,[(0,0),(.12,.05),(.286,1),(.43,.90),(.75,.25),(1,0)])
        follow = curve(t,[(0,0),(.27,0),(.46,1),(.8,.2),(1,0)])
        step = curve(t,[(0,0),(.26,1),(.63,1),(1,0)])
        lift = curve(t,[(0,0),(.13,.055),(.26,0),(.63,0),(.80,.04),(1,0)])
        motion.hips(p,x=-.004-.045*drive,y=-.025-.045*wind-.025*drive,
                    z=-.045*wind+.115*drive,pitch=6*drive,
                    yaw=7*wind-8*drive,roll=2*drive)
        p['Spine'] = rotation(1.1-5*wind+9*drive,10*wind-15*drive,-2*drive)
        p['Chest'] = rotation(-.7-3*wind+5*follow,7*wind-10*follow)
        p['Neck'] = rotation(-.3-8*drive,-8*wind+14*drive)
        p['Head'] = rotation(-.2-9*drive,-12*wind+15*drive)
        motion.grounded_leg(p,'Left',forward=.19*step,clearance=lift,spread=-.025*step)
        motion.grounded_leg(p,'Right',pitch=18*drive)
        p['RightShoulder'] = rotation(-5*drive,-5*drive,-2*follow)
        p['LeftShoulder'] = rotation(-2*drive,3*drive,2*drive)
        wrist,hand = motion.joint(neutral,'RightHand')
        target = add(scale(wrist,1-drive),scale((.12,1.10,.65),drive))
        target = add(target,(.025*wind,.10*wind,-.09*wind))
        elbow = motion.joint(neutral,'RightLowerArm')[0]
        pole = add(scale(elbow,1-drive),scale((.58,.95,.12),drive))
        motion.reach(p,'RightHand',target,pole,
                     blend(hand,rotation(0,-90,90),drive))
        motion.arm(p,'Left',-7+32*drive+8*wind,13+33*drive,76.5-13*drive,
                   twist=8*follow,wrist=6*follow)
        motion.fingers(p,'open',drive,'Right')
        motion.fingers(p,'open',.45*drive,'Left')
        return neutral if t in (0,1) else p

    def stumble(t):
        p = motion.idle(0)
        fall = curve(t, [(0,0),(.12,.025),(.4,.35),(.7,.87),(.86,1),(1,1)])
        catch = curve(t, [(0,0),(.16,.3),(.38,1),(.7,.75),(1,.65)])
        tuck = curve(t, [(0,0),(.18,1),(.52,.65),(.9,.15),(1,.15)])
        motion.hips(p, y=-.025*(1-fall), pitch=90*fall, yaw=3*math.sin(math.pi*fall))
        p['Spine'] = rotation(1.1+10*catch*(1-fall), 4*tuck*(1-fall))
        p['Chest'] = rotation(-.7+8*catch*(1-fall), -3*tuck*(1-fall))
        p['Neck'] = rotation(-.3-9*catch)
        p['Head'] = rotation(-.2-12*catch)
        for side, s in SIDES:
            p[side+'Shoulder'] = rotation(-4*catch, -s*7*catch, s*3*catch)
            motion.arm(p, side, (-7-(87+s*4)*catch)*(1-smooth((t-.68)/.28)), 14+28*fall,
                       77-17*catch, wrist=-12*catch)
            settle = smooth((t-.62)/.34)
            p[side+'UpperLeg'] = rotation((-29 if s < 0 else 16)*tuck*(1-settle)-18*settle)
            p[side+'LowerLeg'] = rotation((60 if s < 0 else 35)*tuck*(1-settle)+18*settle)
            p[side+'Foot'] = rotation(-18*tuck*(1-settle)-90*settle)
            p[side+'Toes'] = rotation(5*tuck*(1-settle))
            motion.fingers(p, 'open', catch, side)
        return motion.idle(0) if t == 0 else p

    # Align with the GLB preview's 30 Hz bake while keeping smooth subframes.
    write('tackle', .5, samples(tackle, 46))
    write('shove', .7, samples(shove,43))
    write('stumble', 1, samples(stumble))
