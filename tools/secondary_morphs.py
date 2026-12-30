"""Conform the shared garment to contours baked from the supplied GLBs."""
import json
import math
from pathlib import Path
from functools import lru_cache

SPEC = json.loads(Path(__file__).with_name('secondary_breast_morphs.json').read_text())
TARGETS = SPEC['targets']
REFERENCE = json.loads(Path(__file__).with_name('secondary_chest_reference.json').read_text())


def smooth(a, b, x):
    t = min(1, max(0, (x-a)/(b-a)))
    return t*t*(3-2*t)


def attachment(p):
    x,y,z = p
    return (.98*smooth(.015,.075,z)*smooth(.96,1.015,y)
            *(1-smooth(1.24,1.285,y))*(1-smooth(.15,.215,abs(x))))


def cubic(a,b,c,d,t):
    return b+.5*t*(c-a+t*(2*a-5*b+4*c-d+t*(3*(b-c)+d-a)))


def contour(name, x, y):
    atlas = REFERENCE[name]
    x0,x1,y0,y1 = atlas['bounds']
    x,y=max(x0,min(x1,x)),max(y0,min(y1,y))
    u=(x-x0)/(x1-x0)*(atlas['width']-1)
    v=(y-y0)/(y1-y0)*(atlas['height']-1)
    i,j=math.floor(u),math.floor(v)
    def row(dy):
        values=atlas['surface'][max(0,min(atlas['height']-1,j+dy))]
        return cubic(*(values[max(0,min(atlas['width']-1,i+dx))] for dx in (-1,0,1,2)),u-i)
    return max(0,cubic(*(row(dy) for dy in (-1,0,1,2)),v-j))


def profile_height(x, y, target):
    # Transfer the complete donor surface, including the upper chest and
    # underbust, instead of adding its relief onto the old host chest.
    if target['donor'] == 'medium':
        surface=contour('medium',abs(x)/target['source_scale_x'],
                       .827+(y-target['center_y'])/target['source_scale_y'])
        return target['source_offset_z']+surface*target['source_scale_z']
    else:
        medium=TARGETS[1]
        ribcage=medium['source_offset_z']+medium['source_scale_z']*contour(
            'medium',abs(x)/medium['source_scale_x'],
            .827+(y-medium['center_y'])/medium['source_scale_y'])
        # The clean outside half of one donor cup is mirrored within each
        # host cup. The opposite donor half includes the neighboring cup.
        lobes=[contour('large',-.03-math.sqrt(((sign*x-target['center_x'])/target['source_scale_x'])**2+.006**2),
                       -.04+(y-target['center_y'])/target['source_scale_y']) for sign in (-1,1)]
        bridge=max(0,.035-abs(lobes[0]-lobes[1]))
        surface=(max(lobes)+bridge*bridge/(4*.035))*target['source_scale_z']+target['source_offset_z']
        overlap=max(0,.025-abs(ribcage-surface))
        return max(ribcage,surface)+overlap*overlap/(4*.025)


@lru_cache(maxsize=None)
def radius_sample(target_index, angle_index, height_index):
    angle=angle_index*math.pi/192
    y=.94+height_index*.003
    sine,cosine=math.sin(angle),math.cos(angle)
    low,high=.005,.55
    for _ in range(20):
        radius=(low+high)*.5
        if radius*cosine < profile_height(radius*sine,y,TARGETS[target_index]):
            low=radius
        else:
            high=radius
    return (low+high)*.5


def target_point(p, target_index):
    x,y,z=p
    angle=math.atan2(abs(x),max(.001,z))
    u=angle*192/math.pi
    v=max(0,min(120,(y-.94)/.003))
    i,j=math.floor(u),math.floor(v)
    def row(dy):
        return cubic(*(radius_sample(target_index,max(0,min(95,i+dx)),max(0,min(120,j+dy)))
                       for dx in (-1,0,1,2)),u-i)
    radius=cubic(*(row(dy) for dy in (-1,0,1,2)),v-j)
    return (math.copysign(radius*math.sin(angle),x),y,radius*math.cos(angle))


def breast_target(p, size):
    weight = attachment(p)
    if not weight:
        return p
    index=0 if size <= .6 else 1
    lo,hi=TARGETS[index:index+2]
    t = min(1,max(0,(size-lo['size'])/(hi['size']-lo['size'])))
    a,b=target_point(p,index),target_point(p,index+1)
    return tuple(v+weight*((1-t)*pa+t*pb-v) for v,pa,pb in zip(p,a,b))


def write_runtime(path):
    def number(v):
        text=format(v,'.9g')
        return text+('f' if '.' in text or 'e' in text else '.0f')
    rows=[]
    for target in TARGETS:
        values=[target[k] for k in ('size','center_x','center_y','width','upper_height','lower_height','projection')]
        rows.append('    {'+', '.join(map(number,values))+'}')
    Path(path).write_text('// Generated from tools/secondary_breast_morphs.json.\n'
        '// Size, center X/Y, width, upper/lower height, projection.\n'
        'static const float breast_chest_targets[3][7] = {\n'+',\n'.join(rows)+'\n};\n')
