from lib3 import *
# palette
FUR=hexc('8d929c'); FUR_S=hexc('5e636e'); FUR_L=hexc('b9bec7')
DARK=hexc('2a2c33'); DARK_L=hexc('454852')
CREAM=hexc('eceae4'); CREAM_S=hexc('c4c1b8')
OL=hexc('27242c')  # soft dark outline (not pure black)
ORANGE=hexc('ff8a1f'); ORANGE_S=hexc('c25a0c'); ORANGE_L=hexc('ffb35c')
NOSE=hexc('1d1d22'); PINK=hexc('d98a8a')
IRIS=hexc('ffa53a')
def raccoon(c,x=0,y=0,blink=0,look=(0,0),ear=(0,0),tail=0,mouth=0,arms='hold',headtilt=0,brow=0,headdy=0,sleepy=0,cheeks=0,notail=False,wavep=None):
    """sitting raccoon, centered at x, ground y+150 (units at sc). front 3/4 view."""
    X=lambda a:a+x; Y=lambda b:b+y
    # --- tail (ringed), curling on the right
    t=tail
    tail_spine=bez([(X(30),Y(130)),(X(70),Y(140)),(X(86+t),Y(100)),(X(70+t*1.5),Y(70))],30)
    for k,(px,py) in enumerate(tail_spine):
        pass
    # draw tail as thick stroke segments with ring colours
    segs=len(tail_spine)-1
    for k in (range(segs,-1,-1) if not notail else []):
        px,py=tail_spine[k]; r=9+7*math.sin(math.pi*min(1,k/segs*1.05+0.05))
        c.fill('ell',(px,py,r+1.4,r*0.95+1.4),OL,None,None,None)
    for k in (range(segs,-1,-1) if not notail else []):
        px,py=tail_spine[k]; r=9+7*math.sin(math.pi*min(1,k/segs*1.05+0.05))
        ring=(k//4)%2==1
        c.fill('ell',(px,py,r,r*0.95),DARK if ring else FUR,DARK if ring else FUR_S,None,None)
    # tail outline pass (thin outline around whole)
    # --- body
    body=[[(X(-28),Y(146)),(X(-36),Y(116)),(X(-28),Y(92)),(X(0),Y(88))],[(X(0),Y(88)),(X(28),Y(92)),(X(36),Y(116)),(X(28),Y(146))],[(X(28),Y(146)),(X(10),Y(150)),(X(-10),Y(150)),(X(-28),Y(146))]]
    c.fill('blob',body,FUR,FUR_S,FUR_L)
    for (a,b) in ((-30,104),(-32,114),(-30,124),(-28,134),(30,104),(32,114),(30,124),(28,134)):
        sx=1 if a>0 else -1
        c.stroke([(X(a-sx*4),Y(b)),(X(a-sx*1),Y(b+3)),(X(a+sx*1),Y(b+2))],0.8,FUR_S)
    belly=[[(X(-16),Y(146)),(X(-22),Y(120)),(X(-14),Y(100)),(X(0),Y(100))],[(X(0),Y(100)),(X(14),Y(100)),(X(22),Y(120)),(X(16),Y(146))],[(X(16),Y(146)),(X(6),Y(148)),(X(-6),Y(148)),(X(-16),Y(146))]]
    c.fill('blob',belly,CREAM,CREAM_S,None,None)
    # fur tufts on belly
    for (a,b) in ((-6,112),(6,118),(-4,128),(8,134)):
        c.stroke([(X(a-3),Y(b)),(X(a),Y(b+3)),(X(a+3),Y(b))],0.9,CREAM_S,curve=False)
    # feet
    for sx in (-1,1):
        c.fill('ell',(X(sx*18),Y(147),12,6),DARK,None,DARK_L)
        for k in (-4,0,4): c.stroke([(X(sx*18+k),Y(145)),(X(sx*18+k),Y(150))],0.7,OL,curve=False)
    # neckerchief (orange)
    c.fill('blob',[[(X(-26),Y(92)),(X(0),Y(100)),(X(0),Y(100)),(X(26),Y(92))],[(X(26),Y(92)),(X(22),Y(100)),(X(8),Y(106)),(X(0),Y(118))],[(X(0),Y(118)),(X(-8),Y(106)),(X(-22),Y(100)),(X(-26),Y(92))]],ORANGE,ORANGE_S,ORANGE_L,OL,1.1)
    c.fill('ell',(X(0),Y(98),5,4),ORANGE_S,None,ORANGE_L,OL,1)
    # arms
    if arms=='hold':
        for sx in (-1,1):
            c.fill('blob',[[(X(sx*26),Y(98)),(X(sx*36),Y(110)),(X(sx*30),Y(126)),(X(sx*20),Y(128))],[(X(sx*20),Y(128)),(X(sx*14),Y(122)),(X(sx*20),Y(112)),(X(sx*26),Y(98))]],FUR,FUR_S,FUR_L,OL,1.2)
            c.fill('ell',(X(sx*20),Y(127),7,5),DARK,None,DARK_L,OL,1.0)
    elif arms in ('wave','wave2','up'):
        pass
    elif arms=='eat':
        for sx in (-1,1):
            c.fill('blob',[[(X(sx*26),Y(98)),(X(sx*36),Y(106)),(X(sx*22),Y(84)),(X(sx*12),Y(80))],[(X(sx*12),Y(80)),(X(sx*8),Y(86)),(X(sx*18),Y(100)),(X(sx*26),Y(98))]],FUR,FUR_S,FUR_L,OL,1.2)
    elif arms=='none':
        pass
    # --- head
    hx,hy=X(0+headtilt),Y(58+headdy)
    # ears
    for sx in (-1,1):
        ea=ear[0] if sx<0 else ear[1]
        e=[[(hx+sx*20,hy-24),(hx+sx*22,hy-40-ea),(hx+sx*32,hy-50-ea),(hx+sx*42,hy-44-ea)],[(hx+sx*42,hy-44-ea),(hx+sx*48,hy-34),(hx+sx*44,hy-22),(hx+sx*38,hy-16)]]
        c.fill('blob',e,FUR,FUR_S,FUR_L)
        ei=[[(hx+sx*25,hy-24),(hx+sx*27,hy-36-ea),(hx+sx*33,hy-43-ea),(hx+sx*39,hy-40-ea)],[(hx+sx*39,hy-40-ea),(hx+sx*42,hy-32),(hx+sx*40,hy-24),(hx+sx*36,hy-20)]]
        c.fill('blob',ei,DARK,None,None,None)
        c.stroke([(hx+sx*30,hy-41-ea),(hx+sx*34,hy-46-ea),(hx+sx*40,hy-43-ea),(hx+sx*43,hy-36)],1.6,CREAM)
    # head shape with cheek fluff
    head=[[(hx-50,hy+6),(hx-46,hy-30),(hx-16,hy-38),(hx,hy-38)],[(hx,hy-38),(hx+16,hy-38),(hx+46,hy-30),(hx+50,hy+6)],
          [(hx+50,hy+6),(hx+44,hy+10),(hx+46,hy+14),(hx+36,hy+18)],[(hx+36,hy+18),(hx+26,hy+30),(hx+10,hy+34),(hx,hy+34)],
          [(hx,hy+34),(hx-10,hy+34),(hx-26,hy+30),(hx-36,hy+18)],[(hx-36,hy+18),(hx-46,hy+14),(hx-44,hy+10),(hx-50,hy+6)]]
    c.fill('blob',head,FUR,FUR_S,FUR_L,OL,1.3,sd=(4,5))
    # cream face: brows + muzzle area
    for sx in (-1,1):
        c.fill('blob',[[(hx+sx*4,hy-12),(hx+sx*10,hy-30),(hx+sx*30,hy-28),(hx+sx*40,hy-10)],[(hx+sx*40,hy-10),(hx+sx*30,hy-18),(hx+sx*14,hy-18),(hx+sx*4,hy-12)]],CREAM,None,None,None)
        # cheek white fluff
        c.fill('blob',[[(hx+sx*34,hy+4),(hx+sx*48,hy+6),(hx+sx*44,hy+14),(hx+sx*36,hy+18)],[(hx+sx*36,hy+18),(hx+sx*28,hy+22),(hx+sx*24,hy+12),(hx+sx*34,hy+4)]],CREAM,CREAM_S,None,None)
    # mask (dark band) 
    for sx in (-1,1):
        c.fill('blob',[[(hx+sx*2,hy-6),(hx+sx*8,hy-18),(hx+sx*30,hy-18),(hx+sx*44,hy-4)],[(hx+sx*44,hy-4),(hx+sx*42,hy+6),(hx+sx*30,hy+10),(hx+sx*20,hy+10)],[(hx+sx*20,hy+10),(hx+sx*10,hy+10),(hx+sx*4,hy+4),(hx+sx*2,hy-6)]],DARK,None,DARK_L,None)
    # muzzle
    c.fill('blob',[[(hx-14,hy+4),(hx-8,hy-6),(hx+8,hy-6),(hx+14,hy+4)],[(hx+14,hy+4),(hx+20,hy+16),(hx+12,hy+28),(hx,hy+28)],[(hx,hy+28),(hx-12,hy+28),(hx-20,hy+16),(hx-14,hy+4)]],CREAM,CREAM_S,None,None)
    # nose bridge stripe
    c.fill('blob',[[(hx-3,hy-30),(hx-4,hy-14),(hx-3,hy),(hx,hy+4)],[(hx,hy+4),(hx+3,hy),(hx+4,hy-14),(hx+3,hy-30)]],DARK_L,None,None,None)
    # eyes
    lx,ly=look
    for sx in (-1,1):
        ex,ey=hx+sx*20,hy-2+brow*0
        if blink==2:
            c.stroke([(ex-7,ey+2),(ex-3,ey-4),(ex+3,ey-4),(ex+7,ey+2)],1.8,CREAM)
            continue
        if blink:
            c.stroke([(ex-7,ey),(ex-3,ey+3),(ex+3,ey+3),(ex+7,ey)],1.6,CREAM)
            continue
        c.fill('ell',(ex,ey,8,8.5),hexc('f7f4ee'),None,None,OL,0.9)
        c.fill('ell',(ex+lx*2.5,ey+ly*2.5,5.6,6),IRIS,hexc('b8631a'),None,None)
        c.fill('ell',(ex+lx*2.8,ey+ly*2.8,3,3.4),hexc('15141a'),None,None,None)
        c.fill('ell',(ex+lx*2.5+2,ey+ly*2.5-2.4,1.7,1.7),(255,255,255),None,None,None)
        c.fill('ell',(ex+lx*2.5-1.8,ey+ly*2.5+2.4,0.8,0.8),(255,255,255),None,None,None)
        if sleepy:
            c.fill('poly',[(ex-9,ey-10),(ex+9,ey-10),(ex+9,ey-8+sleepy*8),(ex-9,ey-8+sleepy*8)],DARK,None,None,None)
            c.stroke([(ex-8,ey-8+sleepy*8),(ex+8,ey-8+sleepy*8)],1.0,OL,curve=False)
    if brow:
        for sx in (-1,1): c.stroke([(hx+sx*12,hy-16-brow),(hx+sx*20,hy-18-brow*1.5),(hx+sx*28,hy-16-brow)],1.4,DARK,curve=False)
    # nose
    c.fill('blob',[[(hx-6,hy+8),(hx-6,hy+4),(hx+6,hy+4),(hx+6,hy+8)],[(hx+6,hy+8),(hx+4,hy+12),(hx+1,hy+13),(hx,hy+13)],[(hx,hy+13),(hx-1,hy+13),(hx-4,hy+12),(hx-6,hy+8)]],NOSE,None,hexc('6a6a75'),None)
    c.fill('ell',(hx-2,hy+6,1.6,0.9),hexc('9a9aa5'),None,None,None)
    # mouth
    if mouth==0:
        c.stroke([(hx,hy+13),(hx,hy+17)],0.9,OL,curve=False)
        c.stroke([(hx-7,hy+16),(hx-4,hy+20),(hx,hy+17),(hx,hy+17)],0.9,OL); c.stroke([(hx+7,hy+16),(hx+4,hy+20),(hx,hy+17),(hx,hy+17)],0.9,OL)
    else:
        c.fill('blob',[[(hx-7,hy+16),(hx-4,hy+26),(hx+4,hy+26),(hx+7,hy+16)],[(hx+7,hy+16),(hx+3,hy+18),(hx-3,hy+18),(hx-7,hy+16)]],hexc('5a1f26'),None,None,OL,0.8)
        c.fill('ell',(hx,hy+23,3,2),PINK,None,None,None)
    if cheeks:
        for sx in (-1,1): c.fill('ell',(hx+sx*30,hy+14,5,2.6),hexc('e39a9a'),None,None,None)
    # whiskers
    for sx in (-1,1):
        for k in (0,1):
            c.stroke([(hx+sx*14,hy+14+k*3),(hx+sx*24,hy+12+k*4),(hx+sx*32,hy+12+k*6),(hx+sx*38,hy+14+k*8)],0.5,CREAM_S)
    # raised arms are drawn over the head
    if arms in ('wave','wave2'):
        c.fill('blob',[[(X(-26),Y(98)),(X(-36),Y(110)),(X(-30),Y(126)),(X(-20),Y(128))],[(X(-20),Y(128)),(X(-14),Y(122)),(X(-20),Y(112)),(X(-26),Y(98))]],FUR,FUR_S,FUR_L,OL,1.2)
        c.fill('ell',(X(-20),Y(127),7,5),DARK,None,DARK_L,OL,1.0)
        if wavep is None: wavep=0.0 if arms=='wave' else 1.0
        tip=(46+8*wavep,58+8*wavep)
        c.fill('blob',[[(X(24),Y(98)),(X(40),Y(94)),(X(tip[0]),Y(tip[1]+18)),(X(tip[0]+2),Y(tip[1]+2))],[(X(tip[0]+2),Y(tip[1]+2)),(X(tip[0]-8),Y(tip[1])),(X(tip[0]-8),Y(tip[1]+20)),(X(22),Y(90))]],FUR,FUR_S,FUR_L,OL,1.2)
        c.fill('ell',(X(tip[0]-2),Y(tip[1]),7,6.5),DARK,None,DARK_L,OL,1.1)
        for k in (-3,0,3): c.stroke([(X(tip[0]-2+k),Y(tip[1]-6)),(X(tip[0]-2+k*1.3),Y(tip[1]-3))],0.7,DARK_L,curve=False)
    elif arms=='up':
        for sx in (-1,1):
            c.fill('blob',[[(X(sx*24),Y(98)),(X(sx*42),Y(92)),(X(sx*52),Y(60)),(X(sx*48),Y(34))],[(X(sx*48),Y(34)),(X(sx*40),Y(32)),(X(sx*40),Y(70)),(X(sx*22),Y(90))]],FUR,FUR_S,FUR_L,OL,1.2)
            c.fill('ell',(X(sx*44),Y(32),7,6.5),DARK,None,DARK_L,OL,1.1)

def tembed(c,x,y,sc=1.0,wave=0,dial=0,screen=None):
    w,h=64*sc,28*sc
    c.fill('blob',[[(x+h/2,y),(x+w-h/2,y),(x+w-h/2,y),(x+w-h/2,y)],[(x+w-h/2,y),(x+w+2*sc,y),(x+w+2*sc,y+h),(x+w-h/2,y+h)],[(x+w-h/2,y+h),(x+h/2,y+h),(x+h/2,y+h),(x+h/2,y+h)],[(x+h/2,y+h),(x-2*sc,y+h),(x-2*sc,y),(x+h/2,y)]],hexc('24252b'),hexc('101014'),hexc('4a4c55'),OL,1.0)
    c.fill('poly',[(x+7*sc,y+5*sc),(x+33*sc,y+5*sc),(x+33*sc,y+h-5*sc),(x+7*sc,y+h-5*sc)],ORANGE,ORANGE_S,ORANGE_L,hexc('0c0c0e'),0.6)
    pts=[(x+9*sc+k*1.8*sc,y+h/2+math.sin(k*0.9+wave)*4*sc) for k in range(13)]
    c.stroke(pts,1.3*sc,hexc('1a1006'),curve=False)
    cx,cy,r=x+w-15*sc,y+h/2,9*sc
    c.fill('ell',(cx,cy,r,r),hexc('121216'),None,hexc('3a3b44'),None)
    c.fill('ell',(cx,cy,r*0.5,r*0.5),ORANGE,ORANGE_S,ORANGE_L,None)
    a=dial*math.pi/4
    for k in range(10):
        b=k*2*math.pi/10+a; c.fill('ell',(cx+math.cos(b)*r*0.78,cy+math.sin(b)*r*0.78,0.55*sc,0.55*sc),hexc('8a5a30'),None,None,None)
if __name__=='__main__':
    c=Canvas(200,170,bg=hexc('15121a'),ox=90,oy=14,sc=1.0)
    raccoon(c,0,0,look=(0.3,0.2))
    c.im.resize((800,680),Image.LANCZOS).save('/tmp/coon_big.png')
