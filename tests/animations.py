"""Check authored motion in joint space, independent of the rendering backend."""
import json
import math
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
from motion import IDENTITY, add, mul, rotate, blend, scale, sub, dot, unit, inverse


def read_clip(path):
    lines = path.read_text().splitlines()
    duration, count = lines[0].split()
    count = int(count)
    tracks = {}
    for line in lines[1:]:
        row = line.split()
        position = row[0] == '@translation'
        name, parent, *values = row[1:] if position else row
        width = 3 if position else 4
        assert len(values) == width*count, path
        keys = [tuple(map(float, values[i:i+width])) for i in range(0, len(values), width)]
        assert all(math.isfinite(v) for key in keys for v in key), path
        if not position:
            assert all(abs(sum(v*v for v in q)-1) < .00001 for q in keys), path
        tracks[name, position] = (parent, keys)
    return float(duration), count, tracks


def rig():
    raw = (ROOT/'assets/characters/humanoid.glb').read_bytes()
    doc = json.loads(raw[20:20+struct.unpack_from('<I', raw, 12)[0]])
    parents = {child: i for i, n in enumerate(doc['nodes']) for child in n.get('children', [])}
    return {n['name']: (doc['nodes'][parents[i]]['name'] if i in parents else '-', n['translation'])
            for i, n in enumerate(doc['nodes']) if 'name' in n}


def world(nodes, tracks, frame):
    result = {}
    def joint(name):
        if name in result:
            return result[name]
        parent, position = nodes[name]
        position = tracks.get((name, True), (None, [position]))[1]
        position = position[min(frame, len(position)-1)]
        rotation = tracks.get((name, False), (None, [IDENTITY]))[1]
        rotation = rotation[min(frame, len(rotation)-1)]
        if parent != '-':
            pp, pq = joint(parent)
            position, rotation = add(pp, rotate(pq, position)), mul(pq, rotation)
        result[name] = (position, rotation)
        return result[name]
    for name in nodes:
        joint(name)
    return result


def at_phase(nodes, tracks, phase):
    sampled = {}
    for key, (parent, keys) in tracks.items():
        frame = phase*(len(keys)-1)
        first, weight = int(frame), frame-int(frame)
        a,b = keys[first], keys[min(first+1,len(keys)-1)]
        q = add(scale(a,1-weight),scale(b,weight)) if key[1] else blend(a,b,weight)
        sampled[key] = (parent,[q])
    return world(nodes,sampled,0)


def limb_flexion(pose, side, limb):
    end = 'Foot' if limb == 'Leg' else 'Hand'
    first = sub(pose[side+'Lower'+limb][0],pose[side+'Upper'+limb][0])
    second = sub(pose[side+end][0],pose[side+'Lower'+limb][0])
    return math.degrees(math.acos(max(-1,min(1,dot(unit(first),unit(second))))))


def knee_flexion(pose, side):
    return limb_flexion(pose,side,'Leg')


def sole_height(nodes, rest, pose, side):
    foot, q = pose[side+'Foot']
    sole = rest[side+'Foot'][0][1]
    toe = nodes[side+'Toes'][1][2]
    return foot[1]+min(rotate(q,(0,-sole,z))[1] for z in (-toe*.35,toe))


def hand_clearance(path, poses):
    # Sample the wrist, knuckles and fingertips against the trunk, thighs
    # and head. A wrist alone can clear the body while the fingers cut through.
    def clearance(p, a, b):
        axis = sub(b,a)
        u = max(0, min(1, dot(sub(p,a),axis)/dot(axis,axis)))
        return math.dist(p, add(a,scale(axis,u)))

    for frame,w in enumerate(poses):
        origin,q = w['Head']
        head = add(origin,rotate(q,(0,.058,0)))
        thighs = [(w[s+'UpperLeg'][0],w[s+'LowerLeg'][0]) for s in ('Left','Right')]
        for side in ('Left','Right'):
            for part in ('Hand','MiddleProximal','ThumbDistal','IndexDistal','MiddleDistal','LittleDistal'):
                bone = side+part
                p = w[bone][0]
                assert clearance(p,w['Hips'][0],w['Neck'][0]) > .19, (path,frame,bone,'torso')
                assert math.dist(p,head) > .215, (path,frame,bone,'head')
                assert all(clearance(p,a,b) > .14 for a,b in thighs), (path,frame,bone,'thigh')


def performance(nodes, path, tracks):
    poses = [at_phase(nodes,tracks,i/120) for i in range(121)]
    rest = world(nodes,{},0)
    def travel(name):
        return max(math.dist(w[name][0],poses[0][name][0]) for w in poses)
    def span(name, axis):
        return max(w[name][0][axis] for w in poses)-min(w[name][0][axis] for w in poses)
    name = path.stem
    if name in ('button_press','shove'):
        assert span('Hips',2) > (.065 if name == 'button_press' else .14), (path,'missing weight transfer')
        assert span('Hips',1) > .035, (path,'missing compression')
        assert travel('LeftHand') > .08, (path,'frozen counterbalance')
        for side in ('Left','Right'):
            bends = [knee_flexion(w,side) for w in poses]
            assert max(bends)-min(bends) > 12, (path,side,'unresponsive legs')
            assert min(sole_height(nodes,rest,w,side) for w in poses) > -.004, (path,'buried shoe')
        if name == 'button_press':
            clearances = []
            for i,w in enumerate(poses):
                age = i/120*.4
                clamp = lambda v: max(0,min(1,v))
                top = 1.145-.114*clamp((age-.075)/.045)*clamp((.20-age)/.08)
                index = w['RightIndexDistal'][0]
                if math.hypot(index[0],2.05-index[2]) < 1.59:
                    clearances.append(index[1]-top)
            # The distal joint is about 2 cm above the touching finger surface.
            assert .018 < min(clearances) < .03, (path,'button clearance',min(clearances))
        if name == 'shove':
            assert span('LeftFoot',2) > .18, (path,'missing support step')
            hit = at_phase(nodes,tracks,.2/.7)
            assert abs(sole_height(nodes,rest,hit,'Left')) < .004, (path,'push before plant')
            coil = at_phase(nodes,tracks,.1/.7)
            for side,sign in (('Left',-1),('Right',1)):
                hand,q = hit[side+'Hand']
                assert hand[2]-coil[side+'Hand'][0][2] > .55, (path,side,'short push')
                assert rotate(q,(sign,0,0))[1] > .95, (path,side,'palm not upright')
                assert limb_flexion(coil,side,'Arm') > 100, (path,side,'missing windup')
                assert limb_flexion(hit,side,'Arm') < 35, (path,side,'late extension')
                assert limb_flexion(poses[72],side,'Arm') > 80, (path,side,'missing recoil')
            assert abs(hit['LeftHand'][0][2]-hit['RightHand'][0][2]) < .03, (path,'split impact')
    elif name == 'stumble':
        hand_clearance(path, poses)
        # The chest leads the trip. Hands trail at hip level until takeoff.
        for w in poses[:40]:
            for side in ('Left','Right'):
                wrist = w[side+'Hand'][0]
                assert wrist[1] < w['Hips'][0][1]+.075, (path,side,'early reach')
                assert w[side+'MiddleDistal'][0][1] < wrist[1], (path,side,'early guard')
        # Once airborne, both palms guard the face before the staggered catch.
        for w in poses[47:54]:
            head = w['Head'][0]
            for side,sign in (('Left',-1),('Right',1)):
                wrist = w[side+'Hand'][0]
                tip = w[side+'MiddleDistal'][0]
                assert w[side+'Toes'][0][1] > .13, (path,side,'grounded guard')
                assert 0 < sign*(wrist[0]-head[0]) < .17, (path,side,'wide guard')
                assert wrist[1] < head[1] < tip[1] and wrist[2] > head[2]+.20, (path,side,'low guard')
        # The clip must reach the floor on its own, including in Model Studio.
        prone = poses[-1]
        assert poses[0]['Hips'][0][1]-prone['Hips'][0][1] > .58, (path,'missing drop')
        assert .14 < prone['Hips'][0][1] < .19, (path,'unsupported hips')
        assert min(w['Head'][0][1] for w in poses) > .17, (path,'buried head')
        catch = at_phase(nodes,tracks,.58)
        assert catch['RightHand'][0][1] < .06 and catch['LeftHand'][0][1] > .1, (path,'staggered catch')
        assert catch['RightFoot'][0][1]-catch['LeftFoot'][0][1] > .12, (path,'trailing heel')
        for side in ('Left','Right'):
            hand = side+'Hand'
            assert .035 < prone[hand][0][1] < .06, (path,side,'unbraced palm')
            assert max(math.dist(w[hand][0],prone[hand][0]) for w in poses[75:]) < .005, (path,side,'palm drift')
            assert limb_flexion(prone,side,'Arm') > 110, (path,side,'rigid landing')
            assert min(w[side+'LowerLeg'][0][1] for w in poses) > .078, (path,side,'buried knee')
            assert .10 < prone[side+'Foot'][0][1] < .15, (path,side,'unsupported foot')
    elif name == 'throw':
        for contact in ('LeftHand','LeftFoot','RightFoot'):
            assert travel(contact) < .002, (path,contact,'lost bike contact',travel(contact))
        assert span('RightHand',0) > .45 and span('RightHand',2) > .4, (path,'missing throwing arc')
        headings = [math.atan2(*[rotate(w['Chest'][1],(0,0,1))[i] for i in (0,2)]) for w in poses]
        assert max(headings)-min(headings) > math.radians(40), (path,'missing torso coil')
    elif name in ('walk','walk_f'):
        duration,_,_ = read_clip(path)
        assert duration == 1, (path,'normal walking cadence')
        for i,w in enumerate(poses):
            floor = [sole_height(nodes,rest,w,side) for side in ('Left','Right')]
            assert -.003 < min(floor) < .003, (path,'walking contact',i,floor)
            for side,offset in [('Left',0),('Right',.5)]:
                phase = (i/120+offset)%1
                if .04 < phase < .48:
                    assert abs(sole_height(nodes,rest,w,side)) < .003, (path,'lost support',i,side)
        for side in ('Left','Right'):
            bends = [knee_flexion(w,side) for w in poses]
            assert min(bends) < 8 and 55 < max(bends) < 70, (path,'straight support and heel recovery')
            assert .6 < span(side+'Foot',2) < .8, (path,'reference stride')
            assert span(side+'Foot',0) < .002, (path,'lateral shoe skating')
            sign = -1 if side == 'Left' else 1
            assert min(w[side+'Hand'][0][0]*sign for w in poses) > .13, (path,'hand crossing torso')
            elbow = [limb_flexion(w,side,'Arm') for w in poses]
            assert min(elbow) < 12 and max(elbow)-min(elbow) > 12, (path,'rigid elbow')
            assert min(w[side+'LowerArm'][0][1]-w[side+'Hand'][0][1] for w in poses) > .06, (path,'raised walking forearm')
            local = [rotate(inverse(w['Chest'][1]),sub(w[side+'UpperArm'][0],w['Chest'][0])) for w in poses]
            assert max(v[2] for v in local)-min(v[2] for v in local) > .012, (path,'rigid walking clavicle')
            assert .003 < max(v[1] for v in local)-min(v[1] for v in local) < .015, (path,'walking shoulder lift')
        yaw = lambda joint: [math.degrees(math.atan2(rotate(w[joint][1],(0,0,1))[0],
                                                   rotate(w[joint][1],(0,0,1))[2])) for w in poses]
        chest,hips,head = (yaw(j) for j in ('Chest','Hips','Head'))
        assert max(head)-min(head) < 4, (path,'unstable gaze')
        assert sum(a*b for a,b in zip(chest,hips)) < 0, (path,'missing torso counter-rotation')
        if name == 'walk':
            assert .5 < span('LeftHand',2) < .7, (path,'reference arm pendulum')
            assert 16 < max(chest)-min(chest) < 25, (path,'reference shoulder turn')
            assert min(w['RightFoot'][0][0]-w['LeftFoot'][0][0] for w in poses) > .14, (path,'narrow stance')
        else:
            assert .15 < span('LeftHand',2) < .36, (path,'quiet reference arms')
            assert 4 < max(chest)-min(chest) < 10, (path,'quiet shoulder turn')
            assert span('Hips',0) > .045, (path,'missing pelvis transfer')
            assert max(w['RightFoot'][0][0]-w['LeftFoot'][0][0] for w in poses) < .08, (path,'wide stance')
        print(f'PASS  {name}: reference stride, arm swing, counter-rotation, stable gaze and shoe contact')
    elif name == 'run':
        duration,_,_ = read_clip(path)
        assert duration == .5, (path,'reference cadence')
        for i,w in enumerate(poses):
            torso = sub(w['Neck'][0],w['Hips'][0])
            lean = math.degrees(math.atan2(torso[2],torso[1]))
            assert 28 < lean < 32, (path,'reference forward lean',lean)
            assert -.5 < rotate(w['Head'][1],(0,0,1))[1] < -.32, (path,'upright head')
            floors = [sole_height(nodes,rest,w,side) for side in ('Left','Right')]
            assert min(floors) > -.004, (path,'buried shoe',i,floors)
            for side,offset in [('Left',0),('Right',.5)]:
                frame = ((i/120+offset)%1)*12
                if 2 <= frame <= 4:
                    assert abs(sole_height(nodes,rest,w,side)) < .004, (path,side,'lost stance contact')
        for phase,side in ((0,'Left'),(.5,'Right')):
            w = at_phase(nodes,tracks,phase)
            assert min(sole_height(nodes,rest,w,s) for s in ('Left','Right')) > .15, (path,'missing split flight')
            knee,hip = w[side+'LowerLeg'][0],w[side+'UpperLeg'][0]
            assert knee[2]-hip[2] > .27, (path,'short forward reach')
            elbow,shoulder = w[side+'LowerArm'][0],w[side+'UpperArm'][0]
            assert elbow[2] < shoulder[2]-.18, (path,'missing backwards elbow drive')
            assert abs(elbow[1]-shoulder[1]) < .08, (path,'low rear elbow')
        for phase,side in ((.25,'Left'),(.75,'Right')):
            assert knee_flexion(at_phase(nodes,tracks,phase),side) < 12, (path,'crouched support leg')
        for phase,side in ((.75,'Left'),(.25,'Right')):
            w = at_phase(nodes,tracks,phase)
            assert knee_flexion(w,side) > 105, (path,'missing folded heel recovery')
            assert w[side+'Foot'][0][1] > .45, (path,'low heel recovery')
        for side in ('Left','Right'):
            assert span(side+'Hand',2) > .5, (path,'short arm swing')
            # Check the whole stride in the direction of travel. The chest
            # turns far enough to hide an inward swing in chest-local space.
            sign = -1 if side == 'Left' else 1
            for joint in ('LowerArm', 'Hand'):
                lateral = [sign*w[side+joint][0][0] for w in poses]
                assert min(lateral) > .12 and max(lateral) < .26, (path,side,joint,'run arm clearance')
        for phase,side in ((.25,'Left'),(.75,'Right')):
            passing = at_phase(nodes,tracks,phase)
            assert limb_flexion(passing,side,'Arm') < 65, (path,'folded passing elbow')
            assert passing[side+'Hand'][0][1] < passing[side+'LowerArm'][0][1]-.045, (path,'missing forearm drop')
            front = at_phase(nodes,tracks,(phase+.25)%1)
            assert limb_flexion(front,side,'Arm') > 85, (path,'missing elbow recovery')
            assert front[side+'Hand'][0][1] > front[side+'LowerArm'][0][1]+.08, (path,'low forward fist')
        for side in ('Left','Right'):
            # Measure the clavicle separately from the chest's turn.
            local = [rotate(inverse(w['Chest'][1]),sub(w[side+'UpperArm'][0],w['Chest'][0])) for w in poses]
            assert max(v[2] for v in local)-min(v[2] for v in local) > .045, (path,'rigid clavicle')
            assert max(v[1] for v in local)-min(v[1] for v in local) > .02, (path,'missing shoulder lift')
        yaw = [math.degrees(math.atan2(rotate(w['Chest'][1],(0,0,1))[0],
                                      rotate(w['Chest'][1],(0,0,1))[2])) for w in poses]
        assert min(yaw) < -30 and max(yaw) > 30, (path,'short shoulder turn')
        print('PASS  run: reference lean, cadence, shoulder lead, elbow opening, arm clearance, stride and flight')
    else:
        return
    print(f'PASS  {name}: coordinated weight transfer and action contacts')


def recoveries(nodes):
    idle = read_clip(ROOT/'assets/animations/idle.clip')[2]
    neutral = at_phase(nodes, idle, 0)
    names = ('stomach', 'back', 'side_l', 'side_r')
    for kind in names:
        path = ROOT/f'assets/animations/recover_{kind}.clip'
        duration, count, tracks = read_clip(path)
        assert duration == 2.1 and count <= 48, (path, 'recovery timing')
        for (bone, _), (parent, _) in tracks.items():
            assert nodes[bone][0] == parent, (path, bone, 'hierarchy')
        poses = [at_phase(nodes, tracks, t/240) for t in range(241)]
        hand_clearance(path, poses)
        start, end = poses[0], poses[-1]
        forward = rotate(start['Hips'][1], (0,0,1))
        right = rotate(start['Hips'][1], (1,0,0))
        if kind == 'stomach':
            assert forward[1] < -.95, (path, 'not face down')
        elif kind == 'back':
            assert forward[1] > .95, (path, 'not face up')
            # A straight sit-up keeps both shoulders level through the rise.
            for w in poses:
                assert abs(w['LeftUpperArm'][0][1]-w['RightUpperArm'][0][1]) < .06, (path,'side roll')
            for side in ('Left','Right'):
                assert poses[144][side+'Hand'][0][2] > .45, (path,side,'missing forward swing')
        else:
            assert abs(forward[1]) < .1 and right[1]*(1 if kind == 'side_l' else -1) > .95, (path, 'wrong side')
        assert .14 <= start['Hips'][0][1] <= .2, (path, 'unsupported entry')
        for bone in nodes:
            assert math.dist(end[bone][0], neutral[bone][0]) < .00001, (path, bone, 'handoff position')
            assert abs(dot(end[bone][1], neutral[bone][1])) > .99999, (path, bone, 'handoff rotation')
        # Once the lead foot arrives, the second foot moves while the first
        # supports the rise, then their roles swap for the final adjustment.
        planted_from = .45 if kind == 'stomach' else .34 if kind == 'back' else .33
        for i, w in enumerate(poses):
            if i/240 >= planted_from:
                gap = min(abs(sole_height(nodes, neutral, w, side)) for side in ('Left','Right'))
                assert gap < .008, (path, i, 'both soles airborne', gap)
        # The push lasts until the receiving foot is almost fully down.
        if kind == 'stomach':
            for w in poses[48:104]:
                assert min(w[side+'Hand'][0][1] for side in ('Left','Right')) < .065, (path,'early push release')
        elif kind.startswith('side'):
            side = 'Left' if kind == 'side_l' else 'Right'
            for w in poses[48:78]:
                assert w[side+'Hand'][0][1] < .065, (path,'early side push release')
        # Include knees and elbows and inspect interpolated curves.
        peak = max(math.dist(a[k][0],b[k][0]) for a,b in zip(poses,poses[1:]) for k in nodes)
        assert peak < .05, (path, 'joint discontinuity', peak)
        # Measure wrist bend relative to the moving forearm. The free hand
        # on a side rise never braces. The other wrists unwind after push-off.
        free = {'side_l':'Right', 'side_r':'Left'}.get(kind)
        for side in ('Left','Right'):
            release = .34
            if kind == 'stomach':
                release = .43 if side == 'Left' else .46
            start_frame = 0 if side == free else math.ceil(240*(release+.11))
            for w in poses[start_frame:]:
                hand = w[side+'Hand'][1]
                forearm = w[side+'LowerArm'][1]
                assert abs(dot(hand,forearm)) > math.cos(math.radians(20)/2), (path,side,'bent wrist')
        if free:
            for w in poses[120:154]:
                assert w[free+'Hand'][0][1] < w[free+'LowerArm'][0][1]-.07, (path,free,'late free arm')
        # The arms should hang from the elbows as the hips rise, well
        # before the final blend into idle. Check the free hand too.
        for w in poses[170:212]:
            for side in ('Left','Right'):
                wrist = w[side+'Hand'][0]
                assert wrist[1] < w[side+'LowerArm'][0][1]-.09, (path,side,'raised wrist')
                assert w[side+'MiddleDistal'][0][1] < wrist[1]-.09, (path,side,'flat palm')
        supports = ('Left','Right') if kind == 'back' else ('Right' if kind == 'side_r' else 'Left',)
        planted = poses[48:70] if kind == 'back' else poses[24:48]
        for side in supports:
            contact = [w[side+'Hand'][0] for w in planted]
            assert max(v[1] for v in contact) < .065, (path,side,'unplanted support palm')
            assert max(math.dist(v,contact[0]) for v in contact) < .01, (path,side,'sliding support palm')
    print('PASS  recovery: four lying directions, support palms, continuous joints and exact idle handoff')


def check():
    nodes = rig()
    recoveries(nodes)
    # Reference motion quality checks are specific to these full-body sequences.
    # Every declared motion is independently checked by the SDK conformance suite.
    clips = [ROOT/'assets/animations'/f'{name}.clip'
             for name in ('idle','run','shove','stumble','tackle','walk','walk_f')]
    clips += [ROOT/'games'/game/'assets/animations'/f'{name}.clip' for game,name in (
        ('quick_tap','button_press'),('neon_rash','ride'),('neon_rash','throw'))]
    loops = {'idle', 'walk', 'walk_f', 'run', 'tackle', 'ride'}
    for path in clips:
        duration, count, tracks = read_clip(path)
        for (bone, _), (parent, _) in tracks.items():
            assert nodes[bone][0] == parent, (path, bone)
        assert 24 <= count <= 48
        if path.stem in ('shove', 'stumble'):
            assert duration == (.7 if path.stem == 'shove' else 1), (path,'controller timing')
            for (bone,pos),(_,keys) in tracks.items():
                if not pos:
                    assert min(abs(dot(a,b)) for a,b in zip(keys,keys[1:])) > .92, (path,bone,'abrupt rotation')
        if path.stem in loops | {'shove', 'button_press', 'throw'}:
            for key, (_, values) in tracks.items():
                assert math.dist(values[0], values[-1]) < 1e-5, (path, key, 'seam')
        for bone in ['Hips', 'Spine', 'Chest', 'Head', 'LeftUpperArm', 'RightUpperArm',
                     'LeftLowerArm', 'RightLowerArm', 'LeftUpperLeg', 'RightUpperLeg']:
            values = tracks[bone, False][1]
            assert max(math.dist(q, values[0]) for q in values) > .0001, (path, bone, 'frozen')
        performance(nodes,path,tracks)
        if path.stem not in ('tackle', 'idle'):
            continue
        worlds = [world(nodes, tracks, i) for i in range(count)]
        rest = world(nodes, {}, 0)
        max_error = 0
        for i, w in enumerate(worlds):
            if path.stem == 'idle':
                for side in ('Left', 'Right'):
                    error = abs(sole_height(nodes,rest,w,side))
                    max_error = max(max_error, error)
                    assert error < .009, (path, i, side, 'floating stance', error)
            if path.stem == 'tackle':
                head_forward = rotate(w['Head'][1], (0,0,1))
                chest_up = rotate(w['Chest'][1], (0,1,0))
                assert chest_up[2] > .95, (path, 'upright torso')
                torso = tuple(b-a for a,b in zip(w['Hips'][0], w['Neck'][0]))
                lean = math.degrees(math.atan2(torso[2], torso[1]))
                assert 55 < lean < 64, (path, 'reference body line', lean)
                assert -.5 < head_forward[1] < -.2, (path, 'reference downward head angle')
                for side in ('Left', 'Right'):
                    hand, shoulder = w[side+'Hand'][0], w[side+'UpperArm'][0]
                    assert hand[2] < shoulder[2] - .30, (path, side, 'arms not trailing')
                    assert abs(hand[1]-shoulder[1]) < .075, (path, side, 'arms not level')
                floor = []
                for side in ('Left', 'Right'):
                    foot, q = w[side+'Foot']
                    sole = rest[side+'Foot'][0][1]
                    toe = nodes[side+'Toes'][1][2]
                    floor.append(foot[1]+min(rotate(q,(0,-sole,z))[1] for z in (-toe*.35,toe)))
                assert min(floor) > -.001, (path, i, 'ground penetration', floor)
                phase = i/(count-1)*12
                if 3 <= phase <= 5:
                    assert abs(floor[0]) < .002, (path, i, 'left contact', floor)
                if 9 <= phase <= 11:
                    assert abs(floor[1]) < .002, (path, i, 'right contact', floor)
                if .8 < phase < 1.2 or 6.8 < phase < 7.2:
                    assert min(floor) > .1, (path, i, 'missing flight phase', floor)
        if path.stem == 'tackle':
            assert duration == .5
            # The source's high fold, long reach, then compress-and-push sequence.
            for phase, side in ((0,'Left'),(.5,'Right')):
                w=at_phase(nodes,tracks,phase)
                knee, hip = w[side+'LowerLeg'][0], w[side+'UpperLeg'][0]
                assert knee[2]-hip[2] > .26 and hip[1]-knee[1] < .13, (path, 'low knee')
                assert knee_flexion(w,side) > 135, (path, 'heel recovery')
            for phase, side in ((.25,'Left'),(.75,'Right')):
                w=at_phase(nodes,tracks,phase)
                assert knee_flexion(w,side) < 25, (path, 'short forward reach')
        if path.stem == 'tackle':
            print('PASS  tackle: reference body/arm alignment, leg sweep, contact and flight')
        else:
            print(f'PASS  {path.stem}: sole contact error <= {max_error*1000:.1f} mm')
    print(f'PASS  {len(clips)} full-body motions, normalized keys, neutral action endpoints and seamless loops')


if __name__ == '__main__':
    check()
