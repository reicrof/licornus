from math import sin, tau
from motion import rotation, samples, SIDES


def export(motion, write):
    def hover(t):
        p=motion.idle(t)
        p['Spine']=rotation(9)
        for side,k in SIDES:
            p[side+'UpperLeg']=rotation(8+k*6*sin(t*tau))
            p[side+'LowerLeg']=rotation(23-5*k*sin(t*tau))
            motion.arm(p,side,-14,22,43)
        return p

    def lift(t):
        p=hover(t)
        for side,k in SIDES:
            motion.reach(p,side+'Hand',(.285*k,1.02+.04*sin(t*tau),.56),
                         (.49*k,.87,.16),rotation(-12,-k*18))
            motion.fingers(p,'open',1,side)
        return p

    def gild(t):
        p=motion.idle(t)
        p['Chest']=rotation(6,-10)
        motion.reach(p,'RightHand',(.16,1.21+.11*sin(t*tau),.67),
                     (.53,1.06,.28),rotation(-17,0))
        motion.fingers(p,'point',1,'Right')
        return p

    write('hover',1.25,samples(hover))
    write('lift',1.25,samples(lift))
    write('gild',1,samples(gild))
