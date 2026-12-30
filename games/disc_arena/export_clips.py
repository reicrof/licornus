"""Bake locomotion variants around the hips of the shared character."""
from math import sin, cos, pi
from motion import rotation, samples, SIDES, curve


def export(motion,write):
    def tumble(t,side):
        pose=motion.idle(t)
        mid=sin(pi*t)
        phase=t*t*(3-2*t)
        motion.hips(pose,y=.07*mid,roll=side*360*phase,pitch=0 if side else phase*360)
        for hand,s in SIDES:
            motion.arm(pose,hand,-5 if side else -56,11 if side else 66,
                       78-mid*144 if side else 54)
            pose[hand+'UpperLeg']=rotation(-6-53*mid if not side else -4,0,mid*(s*41 if side else 4*s))
            pose[hand+'LowerLeg']=rotation(6+(72 if not side else 5)*mid)
        return pose
    for name,sign in [('cartwheel_l',-1),('cartwheel_r',1),('forward_flip',0)]:
        write(name,.6 if sign else .55,samples(lambda t:tumble(t,sign),37))

    def action(t,mode):
        pose=motion.idle(t)
        throw=mode=='serve'
        wind=curve(t,[(0,1),(.32,0),(1,0)]) if throw else t if mode=='windup' else 0
        release=curve(t,[(0,0),(.32,1),(.55,.78),(1,0)]) if throw else 0
        turn=wind*-35+release*22
        pose['Spine']=rotation(4*wind,.4*turn,0)
        pose['Chest']=rotation(3*wind,.6*turn,0)
        pose['Head']=rotation(0,-turn,0)
        for hand,s in SIDES:
            target=(s*.35,1,.26)
            if mode=='guard' and hand=='Left':
                target=(-.05,1.24,.49)
            if hand=='Right' and mode!='guard':
                target=(.35+.18*wind-.3*release,1+.28*wind+.32*release,.26-.4*wind+.39*release)
            motion.reach(pose,hand+'Hand',target,(s*.55,1.07,-.1),rotation(0,-s*92,0))
            motion.fingers(pose,'narrow_grip',1-release,hand)
        return pose
    for name,duration in [('windup',1),('serve',.45),('guard',1)]:
        write(name,duration,samples(lambda t:action(t,name),31))
    def cheer(t):
        pose=motion.idle(t)
        beat=sin(4*pi*t)
        motion.hips(pose,y=.03*beat,roll=6*cos(2*pi*t))
        for hand,s in SIDES:
            motion.arm(pose,hand,-26,36+13*s*beat,-55+s*beat*18)
        return pose
    write('victory',1.2,samples(cheer,37))
