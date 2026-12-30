import math
from motion import SIDES, curve, rotation, samples, add, scale, blend


def export(motion, write):
    def ride(t):
        p = dict(motion.hands['narrow_grip'])
        a = math.tau*t
        breath, settle = math.sin(a), math.sin(a-.4)
        motion.hips(p, y=-.008+.002*breath, roll=.35*settle)
        p['Spine'] = rotation(14+.7*breath, .4*settle, -.35*settle)
        p['Chest'] = rotation(4+.5*breath, -.4*settle)
        p['Neck'] = rotation(-10-.4*breath)
        p['Head'] = rotation(-8-.8*breath)
        for side, s in SIDES:
            # Opposing shoulder/elbow adjustments keep grip drift small.
            p[side+'Shoulder'] = rotation(-.3*breath, -.2*s*settle)
            motion.arm(p, side, -60-.9*breath, 22+.5*breath, 75,
                       wrist=.5*breath)
            p[side+'UpperLeg'] = rotation(-70-.3*breath)
            p[side+'LowerLeg'] = rotation(76+.5*breath)
            p[side+'Foot'] = rotation(-6-.2*breath)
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
        motion.hips(p,x=.008*wind-.022*release-.012*follow,y=-.008-.012*wind-.012*release,
                    z=.035*release,yaw=5*wind-4*release,roll=-3*wind+4*follow)
        p['Spine'] = rotation(14-3*wind+14*release+10*follow,10*wind-13*release,3*wind-4*follow)
        p['Chest'] = rotation(4-3*wind+5*follow,10*wind-12*release)
        p['Neck'] = rotation(-10+2*wind-9*release-8*follow,-12*wind+15*release)
        p['Head'] = rotation(-8+2*wind-5*release-6*follow,-13*wind+14*release)
        p['RightShoulder'] = rotation(-4*release,5*wind-6*release,-3*follow)
        p['LeftShoulder'] = rotation(-2*release,4*release,2*follow)
        target = tuple(curve(t,[(0,wrist[j]),(.20,(.44,1.04,.10)[j]),
                               (.43,(.22,1.12,.55)[j]),(.64,(-.10,1.04,.47)[j]),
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
