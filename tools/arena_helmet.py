"""Disc Arena open guard, fitted to the shared round head.
Sections, aperture and plates from UltimatronHelmetPresentation.BuildMesh.
"""
from math import pi, sin, cos, sqrt, tau
from mathutils import Vector


def sample(values,y):
    heights=(-95,-70,-25,35,95,145,170,193,211,225)
    i=next((k for k in range(9) if y<=heights[k+1]),8)
    h=heights[i+1]-heights[i]
    t=max(0,min(1,(y-heights[i])/h))

    def slope(k):
        l=max(0,k-1)
        r=min(8,k)
        a=(values[l+1]-values[l])/(heights[l+1]-heights[l])
        b=(values[r+1]-values[r])/(heights[r+1]-heights[r])
        return 2*a*b/(a+b) if a*b>0 else 0

    f=t*t*(3-2*t)
    return values[i]*(1-f)+values[i+1]*f+h*t*(1-t)*((1-t)*slope(i)-t*slope(i+1))


def surface(row,u):
    y=37.5+132.5*sin((row/14-.5)*pi) if row<=14 else 170+55*(row-14)/6
    rx=sample((66,85,102,117,119,112,103,83,52,0),y)
    rz=sample((103,115,126,139,145,143,135,113,79,0),y)
    cut=sample((0,.62,.96,1.02,1.02,.94,0,0,0,0),y)
    if 145<y<170: cut=.94*sqrt((170-y)/25)
    if y<-70: cut=.62*sqrt(max(0,(y+95)/25))
    a=cut+(tau-2*cut)*u
    z=-6+18*min(1,(y+95)/190)+cos(a)*rz-6*max(0,-cos(a))**2*sin((y+95)*pi/320)
    if cut>0:
        blend=max(0,min(1,(abs(u-.5)*2-.62)/.38))
        z+=(sample((97,122,137,145,148,145,147,130,80,0),y)-z)*blend*blend*(3-2*blend)
    return Vector((rx*sin(a),y,z))


def export(part,vert,head):
    vs,ix=[],[]
    def add(p,n,slot):
        pt=(.00202*p.x,1.417+.00151*p.y,.018+.00151*p.z)
        normal=Vector((.748*n.x,n.y,n.z)).normalized()
        vs.append(vert(pt,normal,slot,(head,0,0,0)))
    def polygon(points,slot):
        a,b,c=points[:3]
        n=(b-a).cross(c-a)
        start=len(vs)
        for p in points: add(p,n,slot)
        for i in range(2,len(points)): ix.extend((start,start+i-1,start+i))

    for row in range(20):
        start=len(vs)
        for r in (row,row+1):
            for col in range(49):
                u=col/48
                du=surface(r,u+.001)-surface(r,u-.001)
                dv=surface(min(20,r+.025),u)-surface(max(0,r-.025),u)
                add(surface(r,u),du.cross(dv) if r<20 else Vector((0,1,0)),9 if row<14 else 5)
        for i in range(start,start+48):
            ix.extend([i,i+1,i+50])
            if row<19: ix.extend([i,i+50,i+49])
    front=Vector((0,0,1))
    rim=[surface(r,0) for r in range(15)]+[surface(r,1) for r in range(13,0,-1)]
    edges=[]
    for i,p in enumerate(rim):
        across=front.cross(rim[(i+1)%len(rim)]-rim[i-1]).normalized()
        edges.append([p+x*across+z*front for x,z in [(-9,1),(-6,5),(6,5),(11,0),(11,-9),(-9,-9)]])
    for i,e in enumerate(edges):
        other=edges[i-1]
        for j in range(6): polygon([other[j-1],e[j-1],e[j],other[j]],9)
    for s in (-1,1):
        def plate(coords,slot=5,out=front):
            loop=[Vector((x*s,y,z)) for x,y,z in coords][::s]
            center=sum(loop,Vector())/len(loop)
            inner=[center.lerp(p,.82)+out*4 for p in loop] if slot==5 else loop
            back=[p-out*(45 if slot==5 else 12) for p in loop]
            if out==front and slot==5:
                for p in back: p.x*=.82
            polygon(inner,slot)
            polygon(back[::-1],9)
            for i,p in enumerate(loop):
                polygon([p,loop[i-1],back[i-1],back[i]],9)
                if slot==5: polygon([loop[i-1],p,inner[i],inner[i-1]],9)
        plate([(6,164,155),(82,148,153),(106,161,139),(83,194,139),(20,196,153)])
        plate([(79,-54,145),(110,-32,139),(121,76,137),(111,124,141),(83,104,151)])
        plate([(117,-42,-55),(117,95,-80),(117,135,-20),(117,105,85),(117,-35,95)],out=Vector((s,0,0)))
        plate([(2,157,161),(81,142,159),(81,149,159),(2,164,161)],13)
        plate([(21,171,160),(71,161,158),(76,170,158),(24,181,160)],1)
        plate([(93,39,155),(99,40,154),(105,90,153),(99,97,154)],1)
        plate([(87,-24,154),(94,-20,153),(98,19,154),(91,17,155)],1)
    part('helmet',vs,ix)
