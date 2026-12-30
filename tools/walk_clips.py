"""Two independent walks, authored from the supplied side/front reference videos.

walk_m: walkm.mp4, 2.00–3.00 seconds. walk_f: walkf.mp4, 3.20–7.20 seconds,
with its slowed cycle retimed to one second. Angles and spacing are adapted
from the observed poses to the shared rig; no model or skeleton is duplicated.
"""
import math
from motion import SIDES, add, cycle, inverse, mul, rotate, rotation, samples, smooth, sub, dot


PROFILES = {
    'walk_m': dict(
        # World thigh pitch, knee bend, ankle pitch through one complete stride.
        legs=((-30,5,-15),(-25,15,-2),(-17,18,0),(-5,9,0),(8,5,10),(20,6,25),
              (28,10,44),(22,38,55),(4,62,45),(-14,61,15),(-28,36,-8),(-32,12,-18)),
        arms=((31,9),(33,8),(26,11),(12,15),(-3,22),(-22,31),
              (-28,39),(-30,36),(-21,29),(-7,20),(10,13),(25,10)),
        hip_pitch=3, hip_yaw=5, hip_roll=4, shift=.019, width=.085, bank=0,
        spine_pitch=1, spine_yaw=9, spine_roll=2, chest_yaw=6, chest_roll=1,
        clavicle=5.5, lift=1.5, spread=80, arm_roll=11, wrist_follow=1, toe_out=5),
    'walk_f': dict(
        legs=((-24,4,-13),(-22,11,0),(-15,12,0),(-4,5,0),(8,4,8),(18,5,22),
              (25,8,42),(17,40,55),(-3,62,30),(-20,48,2),(-27,24,-8),(-27,8,-12)),
        # The forearm opens through the passing pose, then folds after the
        # upper arm reverses. This overlap softens the side-view silhouette.
        arms=((12,10),(15,7),(12,6),(5,8),(-4,12),(-13,20),
              (-17,28),(-15,32),(-8,26),(2,18),(9,13),(13,11)),
        hip_pitch=-2, hip_yaw=9, hip_roll=6, shift=.028, width=.028, bank=5,
        spine_pitch=2, spine_yaw=6, spine_roll=3.5, chest_yaw=6, chest_roll=1.5,
        clavicle=3, lift=.9, spread=85, arm_roll=6, wrist_follow=2.5, toe_out=1.5),
}


def export(motion, write):
    def pose(t, profile):
        p = dict(motion.hands['relaxed'])
        motion.fingers(p,'closed',.14 if profile['hip_pitch'] > 0 else .10)
        a = math.tau*t
        turn, weight = math.cos(a), math.sin(a)
        follow = math.cos(a-.13)
        motion.hips(p,x=-profile['shift']*weight,pitch=profile['hip_pitch'],
                    yaw=profile['hip_yaw']*turn,roll=-profile['hip_roll']*weight)
        p['Spine'] = rotation(profile['spine_pitch']+.35*math.sin(2*a),
                              -profile['spine_yaw']*turn,profile['spine_roll']*weight)
        p['Chest'] = rotation(-1 if profile['hip_pitch'] > 0 else 0,
                              -profile['chest_yaw']*follow,profile['chest_roll']*weight)
        neck_yaw = (profile['spine_yaw']+profile['chest_yaw']-profile['hip_yaw'])*.6
        p['Neck'] = rotation(-2 if profile['hip_pitch'] > 0 else 0,neck_yaw*turn,.3*weight)
        p['Head'] = rotation(-1-.25*math.sin(2*a-.2),neck_yaw*follow*2/3,.5*weight)
        heights, ankles = [], {}
        for side,sign in SIDES:
            phase = (t+(0 if sign < 0 else .5)) % 1
            b = math.tau*phase
            swing,bend = (cycle([row[j] for row in profile['arms']],phase) for j in range(2))
            p[side+'Shoulder'] = rotation(-.8*math.sin(b),sign*profile['clavicle']*math.cos(b+.12),
                                          sign*profile['lift']*math.cos(b))
            motion.swing_arm(p,side,swing,bend,profile['spread']+2*math.sin(b-.25),
                             roll=profile['arm_roll']*math.cos(b-.12),
                             pitch=profile['hip_pitch']+profile['spine_pitch']-1,
                             wrist=tuple(profile['wrist_follow']*v for v in
                                         (1.5*math.sin(b-.55),-2*math.sin(b-.65),math.sin(b-.4))))
            thigh,knee,ankle = (cycle([row[j] for row in profile['legs']],phase) for j in range(3))
            thigh_world = rotation(thigh,2*turn,-sign*profile['bank'])
            p[side+'UpperLeg'] = mul(inverse(p['Hips']),thigh_world)
            p[side+'LowerLeg'] = rotation(max(3,knee))
            shin_world = mul(thigh_world,p[side+'LowerLeg'])
            foot_world = rotation(ankle,sign*profile['toe_out'])
            p[side+'Foot'] = mul(inverse(shin_world),foot_world)
            toeoff = smooth((phase*12-3)/2)*(1-smooth((phase*12-6)/1.5))
            p[side+'Toes'] = rotation(-max(0,ankle)*toeoff)
            # The straight support leg sets body height; the recovering leg is
            # free to fold behind it. Keep at least one shoe in contact.
            hip = rotate(p['Hips'],motion.nodes[side+'UpperLeg']['translation'])
            ankle_offset = add(add(hip,rotate(thigh_world,motion.nodes[side+'LowerLeg']['translation'])),
                               rotate(shin_world,motion.nodes[side+'Foot']['translation']))
            # Narrow steps change the leg's lateral reach. Recompute vertical
            # reach before grounding, preserving the reference knee bend.
            leg = sub(ankle_offset,hip)
            dx = sign*profile['width']-p['@translation:Hips'][0]-hip[0]
            dz = leg[2]
            down = math.sqrt(max(.001,dot(leg,leg)-dx*dx-dz*dz))
            ankle_offset = (sign*profile['width']-p['@translation:Hips'][0],hip[1]-down,ankle_offset[2])
            ankles[side] = ankle_offset
            sole = motion.rest[side+'Foot'][1]
            toe = motion.nodes[side+'Toes']['translation'][2]
            bottom = min(rotate(foot_world,(0,-sole,z))[1] for z in (-toe*.35,toe))
            heights.append(-ankle_offset[1]-bottom)
        root = p['@translation:Hips']
        p['@translation:Hips'] = (root[0],max(heights),root[2])
        # A stable lateral foot path allows the pelvis to move over the support
        # leg without dragging the planted shoe sideways.
        for side,sign in SIDES:
            _,orientation = motion.joint(p,side+'Foot')
            knee,_ = motion.joint(p,side+'LowerLeg')
            motion.reach(p,side+'Foot',add(p['@translation:Hips'],ankles[side]),knee,orientation)
        return p

    for name,profile in PROFILES.items():
        write(name,1,samples(lambda t: pose(t,profile),31))
