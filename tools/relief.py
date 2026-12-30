"""Parametric Midas nameplate relief, in units of button height."""
from math import atan2, cos, sin, pi, floor, hypot, sqrt
from PIL import Image


def plate(width, height):
    aspect = width/height
    result = Image.new("RGBA",(width,height))
    pixels = result.load()
    half = aspect/2
    # A small forward tilt gives horizontal surfaces a light-facing shoulder.
    def normal(nx,ny,nz):
        return (round(127.5*(1+nx)),round(127.5*(1+ny*.9962+nz*.0872)),
                round(127.5*(1+nz*.9962-ny*.0872)),255)

    pitch = (aspect-.44)/max(1,floor((aspect-.45)/.19))
    for j in range(height):
        for i in range(width):
            x,y = (i+.5)/height-half,.5-(j+.5)/height
            dx,dy = abs(x)-half+.15,abs(y)-.35
            d = .15-(hypot(max(dx,0),max(dy,0))+min(max(dx,dy),0))
            if d<.014:
                continue
            if d>.125:
                pixels[i,j]=normal(0,0,1)
                continue
            angle = atan2(max(0,dy),max(0,dx)) if dx>0 or dy>0 else pi*.5 if dy>dx else 0
            bevel = min(1,(.125-d)/.03)+min(1,max(0,(.095-d)/.051))+max(0,(.044-d)/.03)
            slope = bevel*pi/6
            for ridge,radius in ((.073,.012),(.026,.008)):
                if abs(d-ridge)<radius:
                    slope=(ridge-d)/radius*1.18
            nx,ny=cos(angle)*sin(slope),sin(angle)*sin(slope)
            nz=cos(slope)
            u=(x+half-.22)/pitch
            sx,sy=(u-round(u))*pitch/.027,(abs(y)-.448)/.027
            if sx*sx+sy*sy<1 and abs(x)<half-.18:
                nx,ny=sx,sy
                nz=sqrt(max(0,1-sx*sx-sy*sy))
            else:
                nx*=1 if x>=0 else -1
            pixels[i,j]=normal(nx,ny*(1 if y>=0 else -1),nz)

    def stroke(x,y,r):
        cx,cy=(x+half)*height,(.5-y)*height
        radius=r*height
        for j in range(max(0,int(cy-radius)),min(height,int(cy+radius)+1)):
            for i in range(max(0,int(cx-radius)),min(width,int(cx+radius)+1)):
                u,v=(i+.5-cx)/radius,(cy-j-.5)/radius
                if u*u+v*v<=1:
                    pixels[i,j]=normal(.91*u,.91*v,sqrt(1-.91**2*(u*u+v*v)))

    # Mirror stems and leaves around each button end. Repeat smaller curls
    # along the rails without stretching the central lettering.
    for sign in (-1,1):
        if aspect>1.6:
            for side in (-1,1):
                for i in range(321):
                    t=i/320
                    a=3.1*pi*t
                    r=.235-.217*t
                    x,y=half-.34+sin(a)*r,.065+cos(a)*r
                    stroke(side*x,sign*y,.009)
                    if i in (24,56,88,120,152):
                        for k in range(24):
                            v=k/24
                            stroke(side*(x+v*(.06*sin(a)+.055*cos(a))),
                                   sign*(y+v*(.06*cos(a)-.055*sin(a))),.021*sin(pi*v)+.001)
        span=max(0,aspect-1.35)
        cells=max(1,int(span/.34))
        for cell in range(cells):
            cx=span*((cell+.5)/cells-.5)
            for k in range(121):
                u=k/120
                angle=2.6*pi*u
                stroke(cx+cos(angle)*(.11-.1*u),sign*(.321+sin(angle)*(.066-.06*u)),.007)
            for k in range(20):
                t=k/20
                stroke(cx-.09-.07*t,sign*(.307+.055*t),.018*sin(pi*t)+.001)
    return result
