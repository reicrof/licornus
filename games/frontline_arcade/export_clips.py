from math import pi,sin
from motion import samples, rotation, SIDES, smooth, blend

def export(m,write):
    def arms(p,extension=0):
        for side,k in SIDES:
            right=k>0
            target=(.22 if right else .12,1.19-.03*k,.22+extension if right else .58+extension*.15)
            m.reach(p,side+'Hand',target,(k*.53,.91,.03),rotation(0,0,12*k))
            m.fingers(p,'narrow_grip',1,side)
        return p
    def salute(t):
        weight = smooth(min(7*t-.3, 6.6-7*t)/.6)
        rest = m.idle(2*t)
        p = rest.copy()
        m.reach(p,'RightHand',(.207,1.65,.176),(.56,1.36,.11),rotation(0,-25,135))
        m.fingers(p,'open',.93,'Right')
        for bone in p:
            if bone.startswith('Right') and p[bone] != rest.get(bone):
                p[bone] = blend(rest.get(bone, rotation(0)), p[bone], weight)
        return p
    def roll(t):
        p=m.idle(0)
        k=min(1,5*t,5*(1-t))
        m.hips(p,y=.97-m.rest['Hips'][1]-.39*k,pitch=360*t-11*k)
        p['Spine']=rotation(28*k)
        p['Chest']=rotation(30*k)
        p['Head']=rotation(39*k)
        for side,sign in SIDES:
            p[side+'UpperLeg']=rotation(-102*k)
            p[side+'LowerLeg']=rotation(135*k)
            p[side+'UpperArm']=rotation(37*k,18*k*sign,-76*sign)
            p[side+'LowerArm']=rotation(-78*k)
        return p
    def prone(t):
        p=m.idle(0)
        m.hips(p,y=.97-m.rest['Hips'][1]-.76*t,pitch=-89*t,roll=5*t)
        for side,sign in SIDES:
            p[side+'UpperArm']=rotation(12*t,0,-sign*(74-23*t))
        return p
    write('standing',3,samples(lambda t:arms(m.idle(t))))
    write('march',.5,samples(lambda t:arms(m.run(t)), 40))
    write('salute',7,samples(salute, 48))
    write('bayonet',.35,samples(lambda t:arms(m.idle(0),.34*sin(pi*t))))
    write('dodge',.30,samples(roll,31))
    write('down',1,samples(prone))
