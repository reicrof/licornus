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
            assert rotate(hit['RightHand'][1],(1,0,0))[1] > .95, (path,'palm not upright')
    elif name == 'throw':
        for contact in ('LeftHand','LeftFoot','RightFoot'):
            assert travel(contact) < .002, (path,contact,'lost bike contact',travel(contact))
        assert span('RightHand',0) > .45 and span('RightHand',2) > .4, (path,'missing throwing arc')
        headings = [math.atan2(*[rotate(w['Chest'][1],(0,0,1))[i] for i in (0,2)]) for w in poses]
        assert max(headings)-min(headings) > math.radians(40), (path,'missing torso coil')
    elif name == 'walk':
        for i,w in enumerate(poses):
            floor = [sole_height(nodes,rest,w,side) for side in ('Left','Right')]
            assert min(floor) > -.004, (path,'buried shoe',i,floor)
            assert min(floor) < .004, (path,'walking flight')
            for side,offset in [('Left',0),('Right',.5)]:
                phase = (i/120+offset)%1
                if .035 < phase < .585:
                    assert abs(sole_height(nodes,rest,w,side)) < .004, (path,'lost stance contact')
        for side in ('Left','Right'):
            assert .42 < span(side+'Hand',2) < .6, (path,'unbalanced walk swing')
            hands = [w[side+'Hand'][0] for w in poses]
            assert abs(sum(v[2] for v in hands)/len(hands)) < .1, (path,'arms held forwards')
            sign = -1 if side == 'Left' else 1
            assert min(v[0]*sign for v in hands) > .13, (path,'hand crossing torso')
            assert min(w[side+'LowerArm'][0][1]-w[side+'Hand'][0][1] for w in poses) > .1, (path,'raised walking forearm')
            local = [rotate(inverse(w['Chest'][1]),sub(w[side+'UpperArm'][0],w['Chest'][0])) for w in poses]
            assert max(v[2] for v in local)-min(v[2] for v in local) > .022, (path,'rigid walking clavicle')
            assert .006 < max(v[1] for v in local)-min(v[1] for v in local) < .015, (path,'walking shoulder lift')
        for phase,side in ((.25,'Left'),(.75,'Right')):
            assert limb_flexion(at_phase(nodes,tracks,phase),side,'Arm') < 13, (path,'stiff passing elbow')
            assert 25 < limb_flexion(at_phase(nodes,tracks,(phase+.35)%1),side,'Arm') < 38, (path,'walking elbow recovery')
        yaw = [math.degrees(math.atan2(rotate(w['Chest'][1],(0,0,1))[0],
                                      rotate(w['Chest'][1],(0,0,1))[2])) for w in poses]
        assert 16 < max(yaw)-min(yaw) < 24, (path,'walking shoulder rotation')
        print('PASS  walk: relaxed pendulum, shoulder lead, elbow recovery and torso clearance')
    elif name in ('walk_f','walk_m'):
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
        yaw = lambda joint: [math.degrees(math.atan2(rotate(w[joint][1],(0,0,1))[0],
                                                   rotate(w[joint][1],(0,0,1))[2])) for w in poses]
        chest,hips,head = (yaw(j) for j in ('Chest','Hips','Head'))
        assert max(head)-min(head) < 4, (path,'unstable gaze')
        assert sum(a*b for a,b in zip(chest,hips)) < 0, (path,'missing torso counter-rotation')
        if name == 'walk_m':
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
        for phase,side in ((.25,'Left'),(.75,'Right')):
            passing = at_phase(nodes,tracks,phase)
            assert limb_flexion(passing,side,'Arm') < 65, (path,'folded passing elbow')
            assert passing[side+'Hand'][0][1] < passing[side+'LowerArm'][0][1]-.045, (path,'missing forearm drop')
            front = at_phase(nodes,tracks,(phase+.25)%1)
            assert limb_flexion(front,side,'Arm') > 85, (path,'missing elbow recovery')
            assert front[side+'Hand'][0][0]*(-1 if side=='Left' else 1) > .05, (path,'crossed forward fist')
            assert front[side+'Hand'][0][1] > front[side+'LowerArm'][0][1]+.08, (path,'low forward fist')
        for side in ('Left','Right'):
            # Measure the clavicle separately from the chest's turn.
            local = [rotate(inverse(w['Chest'][1]),sub(w[side+'UpperArm'][0],w['Chest'][0])) for w in poses]
            assert max(v[2] for v in local)-min(v[2] for v in local) > .045, (path,'rigid clavicle')
            assert max(v[1] for v in local)-min(v[1] for v in local) > .02, (path,'missing shoulder lift')
        yaw = [math.degrees(math.atan2(rotate(w['Chest'][1],(0,0,1))[0],
                                      rotate(w['Chest'][1],(0,0,1))[2])) for w in poses]
        assert min(yaw) < -30 and max(yaw) > 30, (path,'short shoulder turn')
        print('PASS  run: reference lean, cadence, shoulder lead, elbow opening, stride and flight')
    else:
        return
    print(f'PASS  {name}: coordinated weight transfer and action contacts')


def check():
    nodes = rig()
    # Reference motion quality checks are specific to these full-body sequences.
    # Every declared motion is independently checked by the SDK conformance suite.
    clips = [ROOT/'assets/animations'/f'{name}.clip'
             for name in ('idle','run','shove','stumble','tackle','walk','walk_f','walk_m')]
    clips += [ROOT/'games'/game/'assets/animations'/f'{name}.clip' for game,name in (
        ('quick_tap','button_press'),('neon_rash','ride'),('neon_rash','throw'))]
    loops = {'idle', 'walk', 'walk_f', 'walk_m', 'run', 'tackle', 'ride'}
    for path in clips:
        duration, count, tracks = read_clip(path)
        for (bone, _), (parent, _) in tracks.items():
            assert nodes[bone][0] == parent, (path, bone)
        assert 24 <= count <= 48
        if path.stem in loops | {'shove', 'button_press', 'throw'}:
            for key, (_, values) in tracks.items():
                assert math.dist(values[0], values[-1]) < 1e-5, (path, key, 'seam')
        for bone in ['Hips', 'Spine', 'Chest', 'Head', 'LeftUpperArm', 'RightUpperArm',
                     'LeftLowerArm', 'RightLowerArm', 'LeftUpperLeg', 'RightUpperLeg']:
            values = tracks[bone, False][1]
            assert max(math.dist(q, values[0]) for q in values) > .0001, (path, bone, 'frozen')
        if path.stem == 'stumble':
            last = world(nodes, tracks, count-1)
            # Dawnstone supplies the fall's existing 0.57 m world drop.
            for side in ('Left', 'Right'):
                assert last[side+'Hand'][0][1] - .57 > .025, (path, 'buried hand')
                foot = last[side+'Foot'][0][1] - .57
                assert .11 < foot < .15, (path, 'unsupported foot', foot)
        performance(nodes,path,tracks)
        if path.stem not in ('walk', 'tackle', 'idle'):
            continue
        worlds = [world(nodes, tracks, i) for i in range(count)]
        rest = world(nodes, {}, 0)
        stance = {'walk': .62, 'tackle': .4}.get(path.stem, 1.)
        max_error = 0
        for i, w in enumerate(worlds):
            for side, offset in [('Left', 0), ('Right', .5)]:
                phase = (i/(count-1)+offset) % 1
                if path.stem == 'idle' or (path.stem != 'tackle' and phase < stance):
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
    print('PASS  Eleven full-body motions, normalized keys, neutral action endpoints and seamless loops')


if __name__ == '__main__':
    check()
