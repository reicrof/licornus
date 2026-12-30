"""A quick reach and press, followed by a visible whole-body recovery."""
from motion import SIDES, add, blend, curve, rotation, samples, scale


def export(motion, write):
    neutral = motion.idle(0)
    wrist, hand = motion.joint(neutral,'RightHand')

    def press(t):
        p = dict(neutral)
        reach = curve(t,[(0,0),(.18,.86),(.28,1),(.40,.94),(.72,.30),(1,0)])
        load = curve(t,[(0,0),(.18,.28),(.30,1),(.45,.85),(.78,.20),(1,0)])
        recover = curve(t,[(0,0),(.36,0),(.60,1),(1,0)])
        motion.hips(p,x=-.004+.032*load,y=-.025-.045*load,z=.075*reach,
                    pitch=3*load,yaw=-5*reach,roll=-2*load)
        p['Spine'] = rotation(1.1+9*load,-5*reach,2*load)
        p['Chest'] = rotation(-.7+5*load,-3*reach)
        p['Neck'] = rotation(-.3-5*load,4*reach)
        p['Head'] = rotation(-.2-5*load,7*reach)
        for side,s in SIDES:
            p[side+'Shoulder'] = rotation(-3*reach,-s*3*reach,-s*2*load)
            motion.leg(p,side)
        # The left arm opens backwards to balance the forward reach.
        motion.arm(p,'Left',-7+24*load-5*recover,13+17*load,76.5-8*load,
                   wrist=5*recover)
        target = add(scale(wrist,1-reach),scale((.19,1.125,.445),reach))
        height = curve(t,[(0,wrist[1]),(.12,1.32),(.18,1.29),(.30,1.125),
                          (.46,1.32),(.62,1.24),(.82,.90),(1,wrist[1])])
        target = (target[0],height,target[2]-.025*recover)
        elbow = motion.joint(neutral,'RightLowerArm')[0]
        pole = add(scale(elbow,1-reach),scale((.56,.91,.08),reach))
        motion.reach(p,'RightHand',target,pole,
                     blend(hand,rotation(24,-90),reach))
        motion.fingers(p,'point',reach,'Right')
        motion.fingers(p,'open',.3*load,'Left')
        return neutral if t in (0,1) else p

    write('button_press',.4,samples(press,37))
