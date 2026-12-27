#!/usr/bin/env python3
"""Original isometric rail sprites, generated from small 3-D meshes.
No external images. Pillow is only needed for regeneration, not playing.
"""
from pathlib import Path
from math import pi, sin, cos, sqrt
from PIL import Image, ImageDraw

OUT = Path(__file__).resolve().parents[2]/"data/images/transit"
SIZE=(96,72)
AA=3

def shade(c,f):
    return tuple(max(0,min(255,round(x*f))) for x in c)+(255,)

class Model:
    def __init__(self): self.faces=[]
    def face(self, pts, color): self.faces.append((pts,color))
    def box(self, u, v, z, l, w, h, color):
        corners=[(u+a*l/2,v+b*w/2,z+c*h) for c in (0,1) for b in (-1,1) for a in (-1,1)]
        for f in ((0,1,3,2),(4,6,7,5),(0,4,5,1),(2,3,7,6),(0,2,6,4),(1,5,7,3)):
            self.face([corners[i] for i in f],color)
    def cyl(self, axis, center, radius, length, color, n=16):
        rings=[]
        for end in (-1,1):
            ring=[]
            for i in range(n):
                a=2*pi*i/n; t=[0.,0.,0.]
                t[axis]=end*length/2
                t[(axis+1)%3]=radius*cos(a)
                t[(axis+2)%3]=radius*sin(a)
                ring.append(tuple(x+y for x,y in zip(center,t)))
            rings.append(ring)
        # distinct caps and manifold tube with consistent outward normals
        self.face(list(reversed(rings[0])),color)
        self.face(rings[1],color)
        for i in range(n):
            j=(i+1)%n;self.face([rings[0][i],rings[0][j],rings[1][j],rings[1][i]],color)
    def render(self, name, direction):
        # Forward is +u. Camera sees the south/east faces. Four cardinal
        # directions follow City Evolution's exact 2:1 isometric projection.
        dx,dy=direction
        def world(p): u,v,z=p;return (dx*u-dy*v,dy*u+dx*v,z)
        def screen(p):
            x,y,z=p
            return ((48+(x-y)*.82)*AA,(53+(x+y)*.41-z*1.05)*AA)
        def normal(p):
            a,b,c=p[:3];u=[b[i]-a[i] for i in range(3)];v=[c[i]-a[i] for i in range(3)]
            n=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]]
            l=sqrt(sum(x*x for x in n)) or 1
            return [x/l for x in n]
        faces=[]
        for pts,c in self.faces:
            q=[world(p) for p in pts];n=normal(q)
            # Lighting uses the absolute normal only for caps with reversed
            # winding (all faces are drawn back-to-front).
            f=.77+.23*abs(n[2])+.09*n[0]-.07*n[1]
            faces.append((sum(x+y+z for x,y,z in q)/len(q),q,shade(c,f)))
        im=Image.new("RGBA",(SIZE[0]*AA,SIZE[1]*AA));d=ImageDraw.Draw(im)
        for _,q,c in sorted(faces,key=lambda f:f[0]):
            d.polygon([screen(p) for p in q],fill=c)
        im=im.resize(SIZE,Image.Resampling.LANCZOS)
        # Fixed canvas and anchor across directions and all carriage types.
        im.save(OUT/f"{name}.png",optimize=True)

IRON=(47,51,51); BLACK=(28,32,30); RED=(120,52,38); GOLD=(180,140,74); GLASS=(49,76,78)
CREAM=(219,202,163); TEAL=(49,97,94)
def chassis(m,length,width,wheels,large=False):
    m.box(0,0,4,length,width,3,IRON)
    for u in wheels:
        for sign in (-1,1):
            m.cyl(1,(u,sign*(width/2+.2),4),3.6 if large else 2.7,1.8,BLACK,12)
            m.cyl(1,(u,sign*(width/2+1.2),4),2.2 if large else 1.3,.8,(111,107,96),12)
    for end in (-1,1):
        m.box(end*(length/2+1.1),0,4,2.6,3,2.5,IRON)

def steam(late):
    m=Model(); chassis(m,63,15,[-22,-10,1,12,23],True)
    m.box(0,0,7,62,14,2,RED)
    m.cyl(0,(5,0,15),7.1,39,(49,69,58) if late else BLACK)
    for u in (-6,9,21):
        m.cyl(0,(u,0,15),7.35,1.2,IRON)
    m.cyl(0,(25,0,15),7.5,2,IRON)
    m.cyl(0,(26.5,0,15),2,1.2,GOLD)
    m.cyl(2,(18,0,24.5),2.7,7,BLACK)
    m.cyl(2,(18,0,27.8),3.5,1.6,IRON)
    m.cyl(2,(4,0,23.5),2.3,3,GOLD)
    m.box(-20,0,9,17,14,15,(54,77,58) if late else (62,58,49))
    m.box(-20,0,24,19,16,2.4,BLACK)
    for sign in (-1,1):
        m.box(-20,sign*7.1,17,8,0.7,5.5,GLASS)
        m.box(-9,sign*7.3,9,23,.7,1.3,GOLD)
        # connecting rod and visible rivets
        m.box(7,sign*8.4,4.8,34,1,1.3,(165,139,99))
    m.box(30,0,6,3,16,2.4,RED)
    return m

def coach(modern):
    m=Model();chassis(m,59,15,[-21,-15,15,21])
    m.box(0,0,7,59,15,13,TEAL if modern else (112,65,48))
    m.box(0,0,20,60,16,2.7,CREAM if modern else (64,69,60))
    for sign in (-1,1):
        m.box(0,sign*7.6,13,58,.5,5,CREAM if modern else (185,148,92))
        for u in (-23,-14,-5,4,13,22):
            m.box(u,sign*8.0,13.5,6.5,.55,4,GLASS)
            m.box(u,sign*8.4,14.2,5.7,.2,.8,(101,139,140))
        m.box(0,sign*7.7,9,57,.5,1.1,GOLD)
    for end in (-1,1):m.box(end*29.6,0,9,.6,5,9,(55,60,54))
    return m

def diesel():
    m=Model();chassis(m,62,15,[-22,-14,14,22])
    m.box(0,0,7,62,15,13,(55,88,92))
    m.box(0,0,20,61,15.5,2,IRON)
    m.box(19,0,22,20,14,2,(105,108,98))
    for sign in (-1,1):
        m.box(17,sign*7.8,15,10,.7,5,GLASS)
        m.box(0,sign*7.8,9,60,.5,2.2,CREAM)
        for u in range(-23,3,3):
            m.box(u,sign*7.8,13,1,.6,5,(27,54,56))
    m.box(31.2,0,14,.5,10,5,GLASS);m.box(31.5,0,11,.5,13,2,CREAM)
    m.box(-4,0,22,7,3,1.8,BLACK)
    return m

for label,model in (("rail-steam",steam(False)),("rail-late-steam",steam(True)),
                    ("rail-coach",coach(False)),("rail-diesel",diesel()),
                    ("rail-modern-coach",coach(True))):
    for d,vec in (("SE",(1,0)),("SW",(0,1)),("NW",(-1,0)),("NE",(0,-1))):
        model.render(label+"-"+d,vec)

# Soft, translucent original particle for steam and diesel exhaust.
from math import exp
smoke = Image.new("RGBA", (48, 48))
for y in range(48):
    for x in range(48):
        r = ((x-23.5)/18)**2 + ((y-23.5)/18)**2
        alpha = int(255*max(0, exp(-2*r)-exp(-3.2)))
        smoke.putpixel((x,y), (222,228,228,alpha))
smoke.save(OUT / "rail-smoke.png")
