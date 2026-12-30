"""Aim and move the entire weapon with the wrist during the 27-tick dip."""
from math import pi, sin
from motion import rotation, samples


def export(motion, write):
    def aim(p, dip=0, drop=0):
        target = (.31+.075*dip, 1.17-drop*dip, .52-.19*dip)
        motion.reach(p, 'RightHand', target, (.62, 1.04-.18*dip, .09),
                     rotation(25*dip, 0, -22*dip))
        motion.fingers(p, 'narrow_grip', 1, 'Right')
        return p

    for name, base, duration in [('idle',motion.idle,3), ('run',motion.run,.5)]:
        write('aim_'+name, duration, samples(lambda t: aim(base(t)), 46))
        for action, drop in [('reload',.45), ('swap',.18)]:
            def lower(t):
                return aim(base(t), sin(t*pi), drop)
            write(action+'_'+name, .45, samples(lower,28))
