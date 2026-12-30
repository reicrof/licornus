from math import pi, sin
from motion import SIDES, rotation, samples


def export(motion, write):
    def pose(kind, t):
        lift = kind == 'celebrate'
        loss = t if kind == 'slump' else 0
        lean = t if kind in ('place','reach') else 0
        breath = sin(2*pi*t)
        p = motion.seated(.78)
        if lean:
            motion.hips(p,y=.78-motion.rest['Hips'][1],z=.21*lean,pitch=16*lean)
        p['Spine'] = rotation(25*lean+25*loss)
        p['Chest'] = rotation(17*loss + 1.4*breath)
        p['Head'] = rotation(32*loss-6*lean, -12*loss, 24*loss + (5*breath if lift else 0))
        for side, sign in SIDES:
            target = (sign*.31, .98-.35*loss+.01*breath, .29-.12*loss)
            palm = rotation(35,-sign*80)
            grip = False
            if lift:
                target = (sign*.35, 1.45+.14*sign+.08*breath, .42)
                palm = rotation(0,0,sign*6*breath)
                grip = True
            if side == 'Left' and kind in ('aim','place','slump'):
                # Keep a common grip from aim through release, including the shot reaction.
                lower=loss or lean
                target = (-.493+.13*lower, 1.395-.515*lower+.008*breath, .118+.70*lower)
                palm = rotation(0,30*(1-lower),-84+166*lower)
                grip = True
            if side == 'Left' and kind == 'reach':
                target = (-.31-.056*lean, .98-.101*lean, .29+.533*lean)
                palm = rotation(35*(1-lean),80*(1-lean),82*lean)
            motion.reach(p,side+'Hand',target,(sign*.75,.88,.03),palm)
            motion.fingers(p,'narrow_grip' if grip else 'open',1 if grip else .52,side)
        return p
    for k in ['rest','aim','place','reach','slump','celebrate']:
        write(k,1,samples(lambda t: pose(k,t),25))
