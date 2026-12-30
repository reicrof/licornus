"""Shared authoring helpers, in the exported humanoid's +Y up, +Z forward frame.

Only motion targets name bones here. Hierarchy, lengths and hand shapes come
from the actual exported assets. No Blender or engine dependency is required.
"""
import math

IDENTITY = (0., 0., 0., 1.)
SIDES = (('Left', -1), ('Right', 1))


def add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def scale(a, s):
    return tuple(x * s for x in a)


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def unit(a):
    return scale(a, 1 / math.sqrt(dot(a, a)))


def mul(a, b):
    return (*add(add(scale(b[:3], a[3]), scale(a[:3], b[3])), cross(a, b)),
            a[3]*b[3]-dot(a[:3], b[:3]))


def inverse(q):
    return (-q[0], -q[1], -q[2], q[3])


def rotate(q, v):
    return mul(mul(q, (*v, 0)), inverse(q))[:3]


def rotation(x=0, y=0, z=0):
    """Degrees, composed as X then Y then Z in the parent frame."""
    angles = [math.radians(a) / 2 for a in (x, y, z)]
    qx = (math.sin(angles[0]), 0, 0, math.cos(angles[0]))
    qy = (0, math.sin(angles[1]), 0, math.cos(angles[1]))
    qz = (0, 0, math.sin(angles[2]), math.cos(angles[2]))
    return mul(mul(qx, qy), qz)


def between(a, b):
    a, b = unit(a), unit(b)
    cosine = max(-1, min(1, dot(a, b)))
    if cosine < -.999999:
        axis = unit(cross(a, (1, 0, 0) if abs(a[0]) < .8 else (0, 1, 0)))
        return (*axis, 0.)
    return unit((*cross(a, b), 1 + cosine))


def blend(a, b, weight):
    """Shortest-arc normalized blend for softly changing finger shapes."""
    if dot(a, b) < 0:
        b = scale(b, -1)
    return unit(add(scale(a, 1-weight), scale(b, weight)))


def smooth(t):
    t = max(0., min(1., t))
    return t*t*(3-2*t)


def curve(t, keys):
    """Smoothly timed anticipation, contact and recovery landmarks."""
    for (a, x), (b, y) in zip(keys, keys[1:]):
        if t <= b:
            return x + (y-x)*smooth((t-a)/(b-a))
    return keys[-1][1]


def cycle(values, t):
    """Periodic cubic interpolation through observed stride landmarks."""
    frame = (t % 1)*len(values)
    i, u = int(frame), frame-int(frame)
    a,b,c,d = (values[j % len(values)] for j in (i-1,i,i+1,i+2))
    return .5*((2*b)+(-a+c)*u+(2*a-5*b+4*c-d)*u*u+(-a+3*b-3*c+d)*u*u*u)


def samples(pose, count=33):
    return [pose(i / (count - 1)) for i in range(count)]


class Motion:
    def __init__(self, nodes, hands):
        self.nodes = nodes
        self.hands = hands
        self.rest = {}
        def rest(name):
            if name not in self.rest:
                node = self.nodes[name]
                parent = node['parent']
                self.rest[name] = add(rest(parent) if parent != '-' else (0, 0, 0), node['translation'])
            return self.rest[name]
        for name in nodes:
            rest(name)

    def fingers(self, pose, name='relaxed', weight=1, side=None):
        for bone, q in self.hands[name].items():
            if side is None or bone.startswith(side):
                pose[bone] = blend(pose.get(bone, self.hands['relaxed'][bone]), q, weight)

    def hips(self, pose, x=0, y=0, z=0, pitch=0, yaw=0, roll=0):
        pose['Hips'] = rotation(pitch, yaw, roll)
        pose['@translation:Hips'] = add(self.rest['Hips'], (x, y, z))

    def leg(self, pose, side, forward=0, lift=0, pitch=0, spread=0):
        """Bake a two-bone leg to a foot target; retain contact during weight shifts."""
        upper, lower, foot = (side + part for part in ('UpperLeg', 'LowerLeg', 'Foot'))
        root = pose.get('Hips', IDENTITY)
        hip = add(pose['@translation:Hips'], rotate(root, self.nodes[upper]['translation']))
        target = add(self.rest[foot], (spread, lift, forward))
        delta = sub(target, hip)
        distance = math.sqrt(dot(delta, delta))
        direction = unit(delta)
        v1, v2 = self.nodes[lower]['translation'], self.nodes[foot]['translation']
        l1, l2 = math.sqrt(dot(v1, v1)), math.sqrt(dot(v2, v2))
        reach = min(l1 + l2 - .0001, max(abs(l1-l2)+.0001, distance))
        along = (l1*l1-l2*l2+reach*reach)/(2*reach)
        bend = math.sqrt(max(0, l1*l1-along*along))
        pole = unit(sub((0, 0, 1), scale(direction, direction[2])))
        thigh = add(scale(direction, along), scale(pole, bend))
        shin = sub(scale(direction, reach), thigh)
        pose[upper] = between(v1, rotate(inverse(root), thigh))
        thigh_world = mul(root, pose[upper])
        pose[lower] = between(v2, rotate(inverse(thigh_world), shin))
        ankle_world = mul(thigh_world, pose[lower])
        pose[foot] = mul(inverse(ankle_world), rotation(pitch))
        pose[side+'Toes'] = rotation(-max(0, pitch)*.55)

    def arm(self, pose, side, swing=-8, bend=15, spread=75, twist=0, wrist=0):
        s = -1 if side == 'Left' else 1
        pose[side+'UpperArm'] = rotation(swing, twist*s, -spread*s)
        pose[side+'LowerArm'] = rotation(0, -bend*s, 0)
        pose[side+'Hand'] = rotation(0, -wrist*s, 0)

    def swing_arm(self, pose, side, swing, bend, spread, roll=0, pitch=0, wrist=(0,0,0)):
        """An arm swing that follows the clavicle, with independent humerus roll.

        Walking and running share the chain; their swing, lead and recovery
        timing remain authored independently. Wrist Y/Z mirror across the body.
        """
        sign = -1 if side == 'Left' else 1
        pose[side+'UpperArm'] = mul(mul(rotation(-pitch),rotation(swing,0,-sign*spread)),
                                   rotation(roll))
        pose[side+'LowerArm'] = rotation(0,-sign*bend)
        pose[side+'Hand'] = rotation(wrist[0],sign*wrist[1],sign*wrist[2])

    def joint(self, pose, name):
        """World joint transform in an authored pose, from the asset hierarchy."""
        node = self.nodes[name]
        position = pose.get('@translation:'+name, node['translation'])
        orientation = pose.get(name, IDENTITY)
        if node['parent'] != '-':
            origin, parent = self.joint(pose, node['parent'])
            position = add(origin, rotate(parent, position))
            orientation = mul(parent, orientation)
        return position, orientation

    def reach(self, pose, end, target, pole, orientation):
        """Bake a two-bone contact, with a world elbow/knee pole and end rotation.

        Shared by the button reach, shove and rider's handlebar/footpeg contacts.
        Only the two ancestors of the requested joint are rotated.
        """
        lower = self.nodes[end]['parent']
        upper = self.nodes[lower]['parent']
        origin, _ = self.joint(pose, upper)
        _, parent = self.joint(pose, self.nodes[upper]['parent'])
        v1, v2 = self.nodes[lower]['translation'], self.nodes[end]['translation']
        l1, l2 = math.sqrt(dot(v1,v1)), math.sqrt(dot(v2,v2))
        delta = sub(target, origin)
        direction = unit(delta)
        distance = min(l1+l2-.0001, max(abs(l1-l2)+.0001, math.sqrt(dot(delta,delta))))
        along = (l1*l1-l2*l2+distance*distance)/(2*distance)
        bend = math.sqrt(max(0, l1*l1-along*along))
        aim = sub(pole, origin)
        normal = unit(sub(aim, scale(direction, dot(aim,direction))))
        first = add(scale(direction,along),scale(normal,bend))
        second = sub(scale(direction,distance),first)
        reference = pose.get(upper,IDENTITY)
        pose[upper] = mul(between(rotate(reference,v1),rotate(inverse(parent),first)),reference)
        upper_world = mul(parent,pose[upper])
        reference = pose.get(lower,IDENTITY)
        pose[lower] = mul(between(rotate(reference,v2),rotate(inverse(upper_world),second)),reference)
        pose[end] = mul(inverse(mul(upper_world,pose[lower])),orientation)

    def grounded_leg(self, pose, side, forward=0, clearance=0, pitch=0, spread=0):
        """Roll over heel/toe without driving the shoe through the floor."""
        sole = self.rest[side+'Foot'][1]
        toe = self.nodes[side+'Toes']['translation'][2]
        bottom = min(rotate(rotation(pitch),(0,-sole,z))[1] for z in (-toe*.35,toe))
        self.leg(pose,side,forward,clearance-bottom-sole,pitch,spread)

    def idle(self, t):
        p = dict(self.hands['relaxed'])
        a = math.tau*t
        breath, shift = math.sin(a), math.sin(a-.45)
        self.hips(p, x=.009*shift, y=-.025+.002*breath, roll=.6*shift)
        p['Spine'] = rotation(1.1+.65*breath, .7*shift, -.65*shift)
        p['Chest'] = rotation(-.7+.55*breath, -.4*shift)
        p['Neck'] = rotation(-.3-.4*breath, -.25*shift)
        p['Head'] = rotation(-.2-.65*breath, .2*math.sin(a+.4), .12*shift)
        for side, s in SIDES:
            p[side+'Shoulder'] = rotation(0, .5*s*breath, -.4*s*breath)
            self.arm(p, side, -7+1.2*math.sin(a-.25+s*.12), 14+s+1.2*breath,
                     77+s*.5, wrist=1.2*math.sin(a-.6))
            self.leg(p, side)
        return p

    def gait(self, t):
        # A relaxed pendulum: shoulder reversal, arm swing, then elbow/wrist recovery.
        arms = ((24,12,83,14),(26,10,84,12),(18,9,85,8),(3,10,86,4),
                (-12,16,85,0),(-23,25,83,-5),(-25,30,82,-8),(-20,31,82,-6),
                (-7,24,84,-1),(9,16,85,6),(20,12,84,12),(24,11,83,14))
        p = dict(self.hands['relaxed'])
        a = math.tau*t
        turn, weight = math.cos(a), math.sin(a)
        step = (t % .5)*2
        # Lowest at double support, highest as the body passes the planted foot.
        height = -.043+.023*math.sin(math.pi*step)**2
        self.hips(p, x=-.027*weight, y=height,
                  z=0, pitch=2,
                  yaw=5*turn, roll=-2.5*weight)
        lead, follow = math.cos(a+.08), math.cos(a-.08)
        p['Spine'] = rotation(1.5+.5*math.sin(2*a),-7.5*lead,2*weight)
        p['Chest'] = rotation(-1,-7*follow,-1.2*lead+.7*weight)
        p['Neck'] = rotation(-1.5,6*lead,.6*lead-.5*weight)
        p['Head'] = rotation(-1-.7*math.sin(2*a-.25),3.5*follow,.6*lead+.3*weight)
        stance, stride = (.62,.18)
        for side,s in SIDES:
            phase = (t+(0 if s < 0 else .5)) % 1
            if phase < stance:
                u = phase/stance
                forward = stride*(1-2*u)
                clearance = 0
                pitch = -12*(1-smooth(u/.22))+23*smooth((u-.5)/.5)
            else:
                u = (phase-stance)/(1-stance)
                # Match the backwards contact speed at both ends of the swing.
                speed = -2*stride*(1-stance)/stance
                forward = -stride*(2*u**3-3*u*u+1)+speed*(u**3-2*u*u+u) \
                          +stride*(-2*u**3+3*u*u)+speed*(u**3-u*u)
                clearance = .075*math.sin(math.pi*u)**1.35
                pitch = curve(u,[(0,23),(.28,8),
                                  (.68,-4),(1,-12)])
            self.grounded_leg(p,side,forward,clearance,pitch)
            arm_phase = math.tau*phase
            swing,bend,spread,roll = (cycle([row[j] for row in arms],phase) for j in range(4))
            retract = 5.5*math.cos(arm_phase+.1)
            lift = 1+1.8*math.cos(arm_phase+.05)
            p[side+'Shoulder'] = rotation(-1.2*math.sin(arm_phase+.1),s*retract,s*lift)
            self.swing_arm(p,side,swing,bend,spread,roll,pitch=2.5,
                           wrist=(1.5*math.sin(arm_phase-.6),-3*math.sin(arm_phase-.7),
                                  1.5*math.sin(arm_phase-.45)))
            self.fingers(p,'closed',.06,side)
        return p

    def run(self, t):
        """Silhouette and timing landmarks from the supplied run.mp4, 0.00–0.50 s.

        World thigh pitch, knee flexion and foot pitch, then world upper-arm
        pitch and elbow bend. The two sides are half a cycle apart. A real
        push/recovery/reach sequence replaces the old oval foot trajectory.
        """
        legs = ((-66,40,-18),(-57,42,-4),(-26,26,0),(8,6,0),
                (30,7,40),(45,8,85),(52,21,112),(54,47,125),
                (18,93,115),(-28,115,105),(-63,85,72),(-62,46,-8))
        # The elbow opens through the passing pose, then folds after the
        # shoulder has driven forward. Clavicles lead the arm reversal.
        arms = ((80,88),(73,92),(45,82),(-12,55),(-39,56),(-45,76),
                (-40,90),(-25,84),(-4,68),(54,108),(80,104),(84,96))
        coil = (1,.95,.55,-.05,-.7,-1,-1,-.9,-.45,.2,.8,1.05)
        scapula = ((14,9,68,30),(13,8,70,28),(8,4,76,18),(-1,-1,84,3),
                   (-10,-3,87,-18),(-12,-1,86,-28),(-10,0,85,-28),(-4,1,83,-18),
                   (4,3,79,0),(12,6,73,18),(16,9,67,28),(16,10,66,32))
        p = dict(self.hands['fist'])
        a = math.tau*t
        turn, sway, bounce = math.cos(a), math.sin(a), math.cos(2*a)
        self.hips(p,x=-.009*sway,pitch=24+.8*bounce,yaw=7*turn,roll=-1.5*sway)
        wind = cycle(coil,t)
        follow = cycle(coil,t-.018)
        p['Spine'] = rotation(10-.5*bounce,-18*wind,2*sway)
        p['Chest'] = rotation(-5,-19*follow,-5*follow+sway)
        p['Neck'] = rotation(-4,16*wind,2*follow-.4*sway)
        p['Head'] = rotation(-1-.7*math.sin(2*a-.25),14*follow,3*follow-.2*sway)
        feet = []
        for side,s in SIDES:
            phase = (t+(0 if s < 0 else .5)) % 1
            upper,bend = (cycle([row[j] for row in arms],phase) for j in range(2))
            retract,lift,spread,twist = (cycle([row[j] for row in scapula],phase) for j in range(4))
            p[side+'Shoulder'] = rotation(-3*math.sin(math.tau*phase-.2),s*retract,s*lift)
            # Keep the animated shoulder's full orientation. Cancelling it down
            # to world yaw made the arms ignore the chest roll and clavicle lift.
            self.swing_arm(p,side,upper,bend,spread,twist,pitch=29,
                           wrist=(3*math.sin(math.tau*phase-.45),
                                  -7*math.sin(math.tau*phase-.55),
                                  2+4*math.sin(math.tau*phase-.35)))
            thigh,knee,ankle = (cycle([row[j] for row in legs],phase) for j in range(3))
            thigh_world = rotation(thigh,2*turn,-s*1.5)
            p[side+'UpperLeg'] = mul(inverse(p['Hips']),thigh_world)
            p[side+'LowerLeg'] = rotation(max(4,knee))
            shin_world = mul(thigh_world,p[side+'LowerLeg'])
            foot_world = rotation(ankle)
            p[side+'Foot'] = mul(inverse(shin_world),foot_world)
            p[side+'Toes'] = rotation(-15*smooth((phase*12-3)/1.5)*(1-smooth((phase*12-5)/1.5)))
            hip = rotate(p['Hips'],self.nodes[side+'UpperLeg']['translation'])
            ankle_offset = add(add(hip,rotate(thigh_world,self.nodes[side+'LowerLeg']['translation'])),
                               rotate(shin_world,self.nodes[side+'Foot']['translation']))
            sole = self.rest[side+'Foot'][1]
            toe = self.nodes[side+'Toes']['translation'][2]
            bottom = min(rotate(foot_world,(0,-sole,z))[1] for z in (-toe*.35,toe))
            feet.append((-ankle_offset[1]-bottom,phase))
        # Two brief ground contacts separated by the reference's long split flight.
        height = cycle((.80,.80,.78,.79,.78,.79)*2,t)
        for contact_height,phase in feet:
            f = phase*12
            contact = smooth((f-1.65)/.35)*(1-smooth((f-4)/.65))
            height += (contact_height-height)*contact
        root = p['@translation:Hips']
        p['@translation:Hips'] = (root[0],max(height,*(height for height,_ in feet)),root[2])
        return p
