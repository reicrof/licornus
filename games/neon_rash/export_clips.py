import math
from motion import SIDES, curve, rotation, samples, add, scale, blend


def export(motion, write):
    def ride(t):
        p = dict(motion.hands['narrow_grip'])
        a = math.tau*t
        breath, settle = math.sin(a), math.sin(a-.4)
        # Match NeonRashCycle's riding contacts on the common humanoid.
        motion.hips(p, y=.85-motion.rest['Hips'][1]+.002*breath, z=-.23, roll=.35*settle)
        p['Spine'] = rotation(56+.7*breath, .4*settle, -.35*settle)
        p['Chest'] = rotation(15+.5*breath, -.4*settle)
        p['Neck'] = rotation(-39-.4*breath)
        p['Head'] = rotation(-32-.8*breath)
        for side, s in SIDES:
            p[side+'Shoulder'] = rotation(-.3*breath, -.2*s*settle)
            motion.reach(p, side+'Hand', (s*.286,.955,.365), (s*.41,1.17,.08), rotation(0,-90*s,0))
            motion.reach(p, side+'Foot', (s*.335,.39,-.57), (s*.26,.56,.18), rotation(123))
            p[side+'Toes'] = rotation()
        return p

    seated = ride(0)
    contacts = {name: motion.joint(seated,name) for name in ('LeftHand','LeftFoot','RightFoot')}
    knees = {side: motion.joint(seated,side+'LowerLeg')[0] for side,_ in SIDES}
    wrist,hand = motion.joint(seated,'RightHand')

    def throw(t):
        p = dict(seated)
        wind = curve(t,[(0,0),(.20,1),(.48,0),(1,0)])
        release = curve(t,[(0,0),(.20,0),(.43,1),(.60,.75),(1,0)])
        follow = curve(t,[(0,0),(.40,0),(.64,1),(.85,.5),(1,0)])
        motion.hips(p,x=.008*wind-.022*release-.012*follow,y=.85-motion.rest["Hips"][1]-.012*wind-.012*release,
                    z=-.23+.035*release,yaw=5*wind-4*release,roll=-3*wind+4*follow)
        p['Spine'] = rotation(56-12*wind-4*release+2*follow,10*wind-13*release,3*wind-4*follow)
        p['Chest'] = rotation(15-3*wind+5*follow,10*wind-12*release)
        p['Neck'] = rotation(-39+9*wind+3*release-4*follow,-12*wind+15*release)
        p['Head'] = rotation(-32+6*wind+release-3*follow,-13*wind+14*release)
        p['RightShoulder'] = rotation(-4*release,5*wind-6*release,-3*follow)
        p['LeftShoulder'] = rotation(-2*release,4*release,2*follow)
        target = tuple(curve(t,[(0,wrist[j]),(.20,(.53,1.09,.07)[j]),
                               (.43,(.31,1.1,.66)[j]),(.64,(-.09,1.04,.47)[j]),
                               (.82,(.02,.99,.37)[j]),(1,wrist[j])]) for j in range(3))
        effort = max(wind,release,follow)
        elbow = motion.joint(seated,'RightLowerArm')[0]
        pole = add(scale(elbow,1-effort),scale((.65,.94,-.15),effort))
        motion.reach(p,'RightHand',target,pole,
                     blend(hand,rotation(0,-80,-12),max(release,follow)))
        motion.fingers(p,'open',release,'Right')
        # The supporting hand and both feet stay on the bike as the body turns.
        position,orientation = contacts['LeftHand']
        motion.reach(p,'LeftHand',position,motion.joint(seated,'LeftLowerArm')[0],orientation)
        for side,_ in SIDES:
            position,orientation = contacts[side+'Foot']
            motion.reach(p,side+'Foot',position,knees[side],orientation)
        return seated if t in (0,1) else p

    write('ride', 2, samples(ride))
    write('throw', .6, samples(throw,37))
