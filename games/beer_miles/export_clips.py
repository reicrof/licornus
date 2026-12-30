"""The pint is held by RightHand, with the glass axis along local Y."""
from math import sin, tau
from motion import rotation, samples, smooth


def export(motion, write):
    def hold(p, lift=0, tilt=0, down=0):
        target = (.365-.252*lift+.06*down, 1.17+.34*lift-.36*down, .47-.114*lift)
        motion.reach(p,'RightHand',target,(.67,1.03+.16*lift,.14),
                     rotation(-tilt,-9-19*lift))
        motion.fingers(p,'narrow_grip',1,'Right')
        return p

    def raise_pint(t):
        return hold(motion.idle(t))

    def sip(t):
        f = smooth(min(1,t*1.6))
        p = motion.idle(t)
        p['Head'] = rotation(-13*f,-6*f)
        p['Neck'] = rotation(-6*f)
        return hold(p,f,46*f)

    def carry(t):
        return hold(motion.run(t),.08*sin(tau*t*2))

    def retch(t):
        p = motion.idle(t)
        f = smooth(min(1,t*10,(1-t)*6))*(.93+.07*sin(3*t*tau))
        p['Spine'] = rotation(18*f)
        p['Chest'] = rotation(23*f)
        p['Head'] = rotation(9*f)
        motion.arm(p,'Left',-18*f,48*f,66)
        return hold(p,down=f)

    def belch(t):
        p = hold(motion.idle(t))
        f = sin(t*tau*.5)
        p['Head'] = rotation(-17*f)
        motion.arm(p,'Left',-32*f,95*f,75-30*f)
        return p

    write('raise_pint',3,samples(raise_pint))
    write('sip',.38,samples(sip,21))
    write('carry',.5,samples(carry,46))
    # Preserve hand contact through the full walk/run blend.
    from walk_clips import export as walks
    def carry_walk(name, duration, frames):
        if name == 'walk':
            write('carry_walk', duration, [hold(p) for p in frames])
    walks(motion, carry_walk)
    write('retch',4.5,samples(retch,46))
    write('belch',1,samples(belch))
