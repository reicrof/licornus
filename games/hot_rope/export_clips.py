from math import sin, pi
from motion import SIDES, rotation, samples


def export(motion, write):
    # Root elevation comes from the collision curve, not a second animation.
    def tuck(t):
        p=motion.idle(0)
        phase=sin(t*pi)
        for side,k in SIDES:
            p[side+'UpperLeg']=rotation(-34*phase)
            p[side+'LowerLeg']=rotation(37*phase)
            p[side+'Foot']=rotation(14*phase)
            motion.arm(p,side,-10,19+7*phase,77-20.4*phase)
        p['Chest']=rotation(7*phase)
        return p
    write('skip',.55,samples(tuck,34))
