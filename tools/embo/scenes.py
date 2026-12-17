from PIL import ImageFilter
from props import *
SC=0.92
# Animation phase of the frame being drawn (set by produce.py): (i, N). With it
# coon_at adds the small, continuous motion of a living animal: breathing,
# a slow head sway, eye drift, eyelid blinks, an ear twitch, a soft shadow.
LIFE=None
def set_life(i,N): 
    global LIFE; LIFE=(i,N)
def set_life_off():
    global LIFE; LIFE=None
def _bump(p,at,w):
    d=abs(((p-at)+0.5)%1.0-0.5)
    return max(0.0,1-d/w)
def life_kw(kw):
    if LIFE is None: return kw
    i,N=LIFE; p=(i/N)%1.0; T=2*math.pi
    kw=dict(kw)
    kw['headdy']=kw.get('headdy',0)+1.1*math.sin(T*2*p)          # breathing
    kw['headtilt']=kw.get('headtilt',0)+1.6*math.sin(T*p+0.7)     # slow sway
    lx,ly=kw.get('look',(0,0))
    kw['look']=(lx+0.12*math.sin(T*p*3+1),ly+0.08*math.sin(T*p*2))
    tw=_bump(p,0.62,0.05)                                          # ear twitch
    e=kw.get('ear',(0,0)); kw['ear']=(e[0]+3*tw,e[1])
    if not kw.get('blink'):
        lid=max(_bump(p,0.18,0.035),_bump(p,0.71,0.035))         # two blinks per loop
        if lid>0: kw['sleepy']=max(kw.get('sleepy',0),2.2*min(1,lid*1.6))
    if kw.get('arms') in ('wave','wave2'):
        kw['arms']='wave'; kw['wavep']=0.5+0.5*math.sin(T*4*p)     # smooth waving
    return kw
def coon_at(c,x,**kw):
    c.sc=SC; c.ox=x*(1-SC)+ (0); c.oy=8
    # raccoon(...,x,...) uses raw coords multiplied by sc; place so centre lands at x
    c.ox=x-x*SC
    # soft contact shadow under the feet
    m,d=c.mask(); X,Y=c.T((x,150)); R=48*c.sc*SS; r=8*c.sc*SS
    d.ellipse((X-R,Y-r,X+R,Y+r),fill=int(255*0.38)); c.paint(m.filter(ImageFilter.GaussianBlur(r*0.9)),(10,8,14))
    raccoon(c,x,0,**life_kw(kw))
def reset(c): c.sc=1; c.ox=0; c.oy=0
def P(c,x,y):
    """raccoon-local point -> screen point (for props held by Embo)"""
    return (x*c.sc+c.ox,y*c.sc+c.oy)
def ix(lst,i):
    """lst[i] for a fractional frame index: linear in-between, wraps around."""
    a=int(math.floor(i)); f=i-a; n=len(lst)
    return lst[a%n]*(1-f)+lst[(a+1)%n]*f
def tail_of(i,n): return 3*math.sin(i/n*2*math.pi*2)+0.8*math.sin(i/n*2*math.pi*3+1)

# ---------------- scenes ----------------
def s_signal(i,N=24):
    c=Canvas(); room_bg(c,i); window(c,i); shelf(c); desk(c)
    c.stroke([(220,92),(228,50),(236,92)],1.0,hexc('3b4770'),curve=False)
    c.fill('ell',(228,49,1.6,1.6),hexc('ff4040') if i%6<3 else hexc('702020'),None,None,None)
    c.glow(150,150,70,hexc('ff9a40'),0.10)
    ear=(0,0); look=(0.2,0.6); blink=0; mouth=0; brow=0; dial=0
    if i==3 or i==21: blink=1
    if 6<=i<=9: look=(0.6,0.8); dial=i-5
    if 10<=i<=19: ear=(5,5); look=(1,-0.4); brow=1
    if 12<=i<=18: mouth=1
    coon_at(c,100,blink=blink,look=look,ear=ear,tail=tail_of(i,N),mouth=mouth,brow=brow)
    reset(c)
    tembed(c,72,108,0.85,wave=i*0.7 if i>=8 else 0,dial=dial)
    for sx in (-1,1): c.fill('ell',(100+sx*28,119,6.5,5.5),DARK,None,DARK_L,OL,1.0)
    if 8<=i<=19: radio_waves(c,228,49,i-8,2.3,3.1,3,7,44)
    if 12<=i<=19: bubble(c,150,22,86,"433,92 MHz!",164)
    return c.out()

def s_sleep(i,N=24):
    c=Canvas(); room_bg(c,i,hexc('151225'),hexc('1f1a30')); window(c,i,moon_at=(282,30))
    # floor
    c.fill('poly',[(-2,146),(322,146),(322,172),(-2,172)],hexc('3a2a3a'),hexc('241a26'),None,OL,0.6)
    # beanbag
    c.fill('blob',[[(40,150),(30,120),(70,96),(100,108)],[(100,108),(130,96),(172,118),(162,150)],[(162,150),(130,160),(70,160),(40,150)]],ORANGE_S,mix(ORANGE_S,(0,0,0),0.4),ORANGE,OL,1.2)
    breath=math.sin(i/N*2*math.pi)
    coon_at(c,100,blink=1,look=(0,0),ear=(0,-2),tail=0,mouth=0,arms='hold',headdy=3+round(breath*1.5),cheeks=1)
    reset(c)
    zzz(c,i,128,48)
    # nightstand + charging T-Embed
    c.fill('poly',[(214,118),(290,118),(290,148),(214,148)],hexc('5a3f2c'),hexc('3a281c'),hexc('7a5a40'),OL,0.8)
    tembed(c,222,98,0.9,wave=0)
    led=0.5+0.5*math.sin(i/N*2*math.pi)
    c.glow(281,104,8,hexc('40ff80'),0.35*led)
    c.fill('ell',(281,104,1.6,1.6),mix(hexc('1a5030'),hexc('70ff a0'.replace(' ','')),led),None,None,None)
    c.stroke([(256,124),(256,140),(300,150)],1.2,hexc('202028'))
    # moonlight on floor
    c.glow(250,150,40,hexc('8090ff'),0.08)
    return c.out()

def s_wave(i,N=20):
    c=Canvas(); c.vgrad((0,0,320,170),hexc('2b1b4a'),hexc('ff8a4a'))
    # sun
    c.glow(250,112,50,hexc('ffcf70'),0.35); c.fill('ell',(250,112,20,20),hexc('ffd27a'),hexc('ffb050'),None,None)
    # hills
    c.fill('poly',[(-2,120)]+[(x,112-10*math.sin(x/45)-6*math.sin(x/17)) for x in range(0,323,8)]+[(322,172),(-2,172)],hexc('5a3a5e'),None,None,None)
    c.fill('poly',[(-2,140)]+[(x,134-6*math.sin(x/30+1)) for x in range(0,323,8)]+[(322,172),(-2,172)],hexc('3e5a3a'),None,hexc('5a7a4a'),None)
    # tower silhouette
    c.stroke([(286,128),(294,70),(302,128)],1.4,hexc('2a1d30'),curve=False); c.stroke([(289,108),(299,108)],1.2,hexc('2a1d30'),curve=False)
    c.fill('ell',(294,69,1.8,1.8),hexc('ff4040') if i%6<3 else hexc('802020'),None,None,None)
    # grass
    r=random.Random(9)
    for _ in range(30):
        gx=r.uniform(0,320); gy=r.uniform(146,168); sw=math.sin(i/3+gx)*1.2
        c.stroke([(gx,gy),(gx+sw,gy-6)],1,hexc('6a9a54'),curve=False)
    arms='wave' if (i//2)%2==0 else 'wave2'
    coon_at(c,110,blink=2 if 6<=i<=14 else (1 if i==18 else 0),look=(0.3,0.2),tail=tail_of(i,N),mouth=1 if 6<=i<=14 else 0,arms=arms,cheeks=1)
    reset(c)
    if 6<=i<=16: bubble(c,166,18,126,"Hallo, ich bin Embo!",176,10)
    return c.out()

def apple(c,x,y,bite=False,r=8):
    c.fill('blob',[[(x,y-r*0.7),(x+r*0.9,y-r*1.2),(x+r*1.3,y-r*0.1),(x+r*0.9,y+r*0.8)],[(x+r*0.9,y+r*0.8),(x+r*0.5,y+r*1.1),(x-r*0.5,y+r*1.1),(x-r*0.9,y+r*0.8)],[(x-r*0.9,y+r*0.8),(x-r*1.3,y-r*0.1),(x-r*0.9,y-r*1.2),(x,y-r*0.7)]],hexc('d8342c'),hexc('8e1a16'),hexc('ff7a6a'),OL,0.9)
    c.stroke([(x,y-r*0.7),(x+1,y-r*1.3)],1.2,hexc('5a3a1a'),curve=False)
    c.fill('ell',(x+r*0.5,y-r*1.25,r*0.35,r*0.18,-0.4),hexc('5fae4a'),None,None,None)
    if bite: c.fill('ell',(x+r*1.15,y-r*0.2,r*0.45,r*0.5),hexc('f3e6c4'),None,None,None)
def s_snack(i,N=24):
    c=Canvas(); room_bg(c,i,hexc('2a2232'),hexc('3a2e3e'))
    # kitchen tiles
    for x in range(0,320,20):
        for y in range(10,140,20): c.fill('poly',[(x+1,y+1),(x+19,y+1),(x+19,y+19),(x+1,y+19)],hexc('3e3446'),None,None,None)
    plant(c,282,146,i); desk(c,146,hexc('8a6a4a'))
    phase=i%12; wash=phase<6
    coon_at(c,110,blink=2 if (not wash and phase>=9) else 0,look=(0,1) if wash else (0.2,0.2),tail=tail_of(i,N),
            mouth=1 if phase in (7,8) else 0,arms='hold' if wash else 'eat',cheeks=1 if not wash else 0)
    reset(c)
    # bowl of water in front
    bx,by=110,140
    if wash:
        ay=126+2*math.sin(phase*1.6); apple(c,bx+3*math.sin(phase*2),ay)
    c.fill('blob',[[(bx-34,by-10),(bx-30,by+6),(bx+30,by+6),(bx+34,by-10)]],hexc('d8dce6'),hexc('9aa0ae'),hexc('ffffff'),OL,1.0)
    c.fill('ell',(bx,by-10,34,5),hexc('5aa8e0'),hexc('2a70a8'),hexc('a8dcff'),OL,0.9)
    if wash:
        for k in range(3):
            ph=(phase/6+k/3)%1
            c.stroke([(bx-10-ph*18,by-10),(bx-14-ph*22,by-16-ph*8)],1.2,mix(hexc('a8dcff'),hexc('3a2e3e'),ph),curve=False)
            c.stroke([(bx+10+ph*18,by-10),(bx+14+ph*22,by-16-ph*8)],1.2,mix(hexc('a8dcff'),hexc('3a2e3e'),ph),curve=False)
        for sx in (-1,1): c.fill('ell',(bx+sx*14,by-12,6,4.5),DARK,None,DARK_L,OL,1.0)
    else:
        mx,my=P(c,110,96)
        apple(c,mx,my,bite=phase>=8)
        for sx in (-1,1): c.fill('ell',(mx+sx*9,my+4,5.5,4.5),DARK,None,DARK_L,OL,1.0)
    if (not wash) and phase>=8: bubble(c,180,24,60,"Mjam!",190,12)
    return c.out()

def trash_can(c,x,y,front=True,lid=0):
    w=70
    if front:
        c.fill('poly',[(x-w/2,y),(x+w/2,y),(x+w/2-6,y+62),(x-w/2+6,y+62)],hexc('6e7884'),hexc('3e4650'),hexc('a8b2bc'),OL,1.1)
        for k in range(-2,3): c.stroke([(x+k*12,y+6),(x+k*11,y+56)],1.4,hexc('545e6a'),curve=False)
        c.fill('poly',[(x-w/2-3,y-2),(x+w/2+3,y-2),(x+w/2+3,y+5),(x-w/2-3,y+5)],hexc('8a949e'),None,hexc('c0c8d0'),OL,0.9)
    else:
        a=lid
        c.fill('poly',[(x-w/2-4,y-6-a*0.2),(x+w/2+4,y-6+a*0.4),(x+w/2+4,y-1+a*0.4),(x-w/2-4,y-1-a*0.2)],hexc('8a949e'),hexc('5a646e'),hexc('c0c8d0'),OL,0.9)
def s_trash(i,N=24):
    c=Canvas(); night_sky(c,i,hexc('0d0f22'),hexc('25203a'),20,3,(0,0,320,60))
    # brick wall
    for row,y in enumerate(range(50,150,10)):
        off=(row%2)*12
        for x in range(-12+off,330,24): c.fill('poly',[(x+1,y+1),(x+23,y+1),(x+23,y+9),(x+1,y+9)],hexc('5a2e2a'),None,hexc('6e3a34'),None)
    c.fill('poly',[(-2,146),(322,146),(322,172),(-2,172)],hexc('2e2e36'),None,hexc('44444e'),OL,0.6)
    # street lamp glow
    c.glow(270,40,50,hexc('ffd890'),0.22); c.fill('poly',[(266,30),(274,30),(276,38),(264,38)],hexc('ffe8a8'),None,None,OL,0.8)
    c.stroke([(270,38),(270,146)],2.4,hexc('20202a'),curve=False)
    rise=ix([60,60,58,56,60,52,40,28,18,10,6,4,4,4,4,4,4,4,4,6,10,20,40,60],i)
    shake=ix([0,0,2,-2,2,-2,1,0],i%8) if i<6 else 0
    cx=120
    if rise<60:
        coon_at(c,cx,blink=1 if i==15 else 0,look=(0.3,-0.3) if i<14 else (0.6,0.2),tail=0,mouth=1 if 10<=i<=18 else 0,
                arms='up' if 10<=i<=18 else 'hold',headdy=0,brow=1 if 8<=i<=12 else 0)
        # we need the raccoon shifted down by rise: redraw using offset
    reset(c)
    return c, rise, shake, cx
def s_trash_frame(i,N=24):
    # render raccoon on separate canvas so it can be shifted and clipped by the can
    base=Canvas(); night_sky(base,i,hexc('0d0f22'),hexc('25203a'),20,3,(0,0,320,60))
    for row,y in enumerate(range(50,150,10)):
        off=(row%2)*12
        for x in range(-12+off,330,24): base.fill('poly',[(x+1,y+1),(x+23,y+1),(x+23,y+9),(x+1,y+9)],hexc('5a2e2a'),None,hexc('6e3a34'),None)
    base.fill('poly',[(-2,146),(322,146),(322,172),(-2,172)],hexc('2e2e36'),None,hexc('44444e'),OL,0.6)
    base.glow(270,40,50,hexc('ffd890'),0.22); base.fill('poly',[(266,30),(274,30),(276,38),(264,38)],hexc('ffe8a8'),None,None,OL,0.8)
    base.stroke([(270,38),(270,146)],2.4,hexc('20202a'),curve=False)
    rise=ix([64,64,64,64,64,58,46,32,20,12,8,6,6,6,6,6,6,6,6,8,14,30,48,64],i)
    lid=ix([0,6,-4,6,-4,14,24,30,30,30,30,30,30,30,30,30,30,30,30,30,30,24,14,0],i)
    cx=120; cy=84
    trash_can(base,cx,cy,front=False,lid=lid) if lid<=0 else None
    if rise<64:
        layer=Canvas(bg=(0,0,0))
        layer.sc=SC; layer.ox=cx-cx*SC; layer.oy=8+rise
        raccoon(layer,cx,0,blink=1 if i==16 else 0,look=(0.3,-0.4) if i<13 else (0.5,0.3),mouth=1 if 10<=i<=18 else 0,
                arms='up' if 10<=i<=18 else 'hold',brow=1 if 8<=i<=12 else 0,cheeks=1 if 12<=i<=18 else 0,notail=True)
        if 10<=i<=18:
            # circuit board held up between the paws
            bx,by=cx,8+rise+22*SC
            layer.sc=1; layer.ox=0; layer.oy=0
            layer.fill('poly',[(bx-22,by-14),(bx+22,by-14),(bx+22,by+6),(bx-22,by+6)],hexc('2e8a4a'),hexc('1a5a2e'),hexc('5ac07a'),OL,1)
            for k in range(4): layer.fill('poly',[(bx-16+k*9,by-10),(bx-11+k*9,by-10),(bx-11+k*9,by-5),(bx-16+k*9,by-5)],hexc('1a1a20'),None,None,None)
            for k in range(6): layer.stroke([(bx-20+k*7,by+2),(bx-20+k*7,by-2)],0.8,hexc('e8c060'),curve=False)
        # mask: only what is above the can rim
        from PIL import ImageDraw
        m=Image.new('L',layer.im.size,0); ImageDraw.Draw(m).rectangle((0,0,layer.im.width,int((cy+3)*SS)),fill=255)
        nonblack=layer.im.convert('L').point(lambda v:255 if v>0 else 0)
        from PIL import ImageChops
        base.im.paste(layer.im,(0,0),ImageChops.multiply(m,nonblack))
    if lid>0: trash_can(base,cx,cy,front=False,lid=lid)
    trash_can(base,cx,cy,front=True)
    if 10<=i<=18:
        base.glow(cx,8+rise+18*SC,26,hexc('fff0a0'),0.18 if i%2 else 0.08)
    if 12<=i<=19: bubble(base,182,30,84,"Ein Fund!",192,12)
    return base.out()

def laptop_back(c,x,y,w=90,h=58,glow=1.0):
    c.fill('poly',[(x-w/2,y-h),(x+w/2,y-h),(x+w/2+4,y),(x-w/2-4,y)],hexc('9aa2ae'),hexc('66707e'),hexc('d0d6de'),OL,1.1)
    # orange sticker logo (small T-Embed)
    tembed(c,x-14,y-h/2-8,0.45)
    c.fill('poly',[(x-w/2-10,y),(x+w/2+10,y),(x+w/2+14,y+6),(x-w/2-14,y+6)],hexc('7a828e'),None,hexc('b0b8c2'),OL,0.9)
def monitor(c,x,y,w,h,t,lines):
    c.fill('poly',[(x-3,y-3),(x+w+3,y-3),(x+w+3,y+h+3),(x-3,y+h+3)],hexc('1a1a20'),None,hexc('3a3a44'),OL,1)
    c.fill('poly',[(x,y),(x+w,y),(x+w,y+h),(x,y+h)],hexc('0c1a14'),None,None,None)
    c.glow(x+w/2,y+h/2,w*0.6,hexc('40ff90'),0.10)
    r=random.Random(7)
    L=[r.randint(4,int(w/3.2)) for _ in range(40)]
    for k in range(int(h/6)):
        idx=int(k+t)%40; ind=(idx%4)*3
        ln=L[idx]
        col=[hexc('50ff90'),hexc('ffb35c'),hexc('7ac8ff')][idx%3]
        c.stroke([(x+4+ind,y+5+k*6),(x+4+ind+min(ln*2.6,w-10-ind),y+5+k*6)],1.6,col,curve=False)
    c.fill('poly',[(x+w/2-6,y+h+3),(x+w/2+6,y+h+3),(x+w/2+10,y+h+14),(x+w/2-10,y+h+14)],hexc('2a2a32'),None,None,OL,0.8)
def s_laptop(i,N=24):
    c=Canvas(); room_bg(c,i,hexc('16141f'),hexc('221d2c')); shelf(c,190,34)
    c.glow(110,80,70,hexc('70d0ff'),0.12)
    blink=1 if i in (5,17) else 0
    coon_at(c,110,blink=blink,look=(0.2,0.9),tail=tail_of(i,N),mouth=0,arms='none',brow=0)
    reset(c)
    desk(c,140,hexc('5a3e2c'))
    # typing paws peeking over the keyboard
    for sx,ph in ((-1,0),(1,1)):
        up=2.5 if (i+ph)%2 else 0
        c.fill('ell',(110+sx*22,134-up,7,5.5),DARK,None,DARK_L,OL,1.0)
    laptop_back(c,110,138)
    monitor(c,222,62,78,50,i,None)
    # coffee mug
    c.fill('poly',[(196,124),(212,124),(211,140),(197,140)],ORANGE,ORANGE_S,ORANGE_L,OL,0.9); c.stroke([(212,128),(217,130),(212,136)],1.4,ORANGE_S)
    for k in range(2):
        ph=((i/12)+k/2)%1
        c.stroke([(203+k*4,120-ph*16),(200+k*4+math.sin(ph*6)*3,112-ph*16),(204+k*4,106-ph*16),(204+k*4,104-ph*16)],1.2,mix(hexc('c0c0d0'),hexc('221d2c'),ph))
    return c.out()

def book(c,x,y,page=0.0):
    # open book, page turning (0..1)
    c.fill('blob',[[(x-36,y-14),(x-18,y-20),(x-4,y-16),(x,y-12)],[(x,y-12),(x+4,y-16),(x+18,y-20),(x+36,y-14)],[(x+36,y-14),(x+36,y+8),(x+36,y+8),(x+36,y+8)],[(x+36,y+8),(x+18,y+4),(x+4,y+8),(x,y+12)],[(x,y+12),(x-4,y+8),(x-18,y+4),(x-36,y+8)],[(x-36,y+8),(x-36,y-14),(x-36,y-14),(x-36,y-14)]],hexc('f5eedc'),hexc('d0c4a4'),None,OL,1)
    for k in range(4):
        c.stroke([(x-30,y-10+k*4.5),(x-6,y-8+k*4.5)],0.9,hexc('8a7a60'),curve=False)
    # little antenna drawing right page
    c.stroke([(x+18,y+2),(x+18,y-12)],1,hexc('8a7a60'),curve=False); c.stroke([(x+12,y+2),(x+18,y-6),(x+24,y+2)],1,hexc('8a7a60'),curve=False)
    for r in (3,6): c.stroke([(x+18+r*math.cos(a),y-12+r*math.sin(a)) for a in (-2.4,-1.57,-0.7)],0.9,ORANGE_S,curve=False)
    if 0<page<1:
        px=x+36-page*72
        c.fill('blob',[[(x,y-12),(x+(px-x)*0.5,y-22+abs(page-0.5)*8),(px,y-18),(px,y-16)],[(px,y-16),(px,y+6),(px,y+6),(px,y+6)],[(px,y+6),(x+(px-x)*0.5,y+2),(x+2,y+10),(x,y+12)]],hexc('fffaf0'),hexc('d8ccb0'),None,OL,0.9)
    c.fill('poly',[(x-38,y+8),(x+38,y+8),(x+38,y+12),(x-38,y+12)],hexc('2d5d7c'),None,None,OL,0.8)
def s_reading(i,N=24):
    c=Canvas(); room_bg(c,i,hexc('2b2030'),hexc('3a2c3a'))
    # armchair back
    c.fill('blob',[[(40,150),(30,60),(70,40),(110,40)],[(110,40),(150,40),(190,60),(180,150)]],hexc('7a3d5c'),hexc('4a2238'),hexc('a05a80'),OL,1.2)
    plant(c,262,146,i); c.fill('poly',[(-2,146),(322,146),(322,172),(-2,172)],hexc('4a3a30'),None,hexc('6a5444'),OL,0.6)
    # floor lamp
    c.stroke([(232,146),(232,40)],2.4,hexc('2a2a32'),curve=False); c.fill('poly',[(218,24),(246,24),(252,42),(212,42)],hexc('ffd890'),hexc('d8a860'),None,OL,1)
    c.glow(232,60,60,hexc('ffd890'),0.15)
    page=(i-14)/6 if 14<=i<20 else 0
    look=(0.4,-0.6) if 8<=i<=11 else (0,1)
    coon_at(c,110,blink=1 if i in (3,22) else 0,look=look,tail=tail_of(i,N),arms='hold',mouth=1 if 8<=i<=11 else 0)
    reset(c)
    bx,by=P(c,110,112)
    book(c,bx,by,page)
    for sx in (-1,1): c.fill('ell',(bx+sx*36,by+2,6,5.5),DARK,None,DARK_L,OL,1.0)
    if 8<=i<=11: bubble(c,176,20,96,"Spannend!",186,12)
    return c.out()

def headphones(c,hx,hy):
    c.stroke([(hx-46,hy),(hx-52,hy-66),(hx+52,hy-66),(hx+46,hy)],5,OL)
    c.stroke([(hx-46,hy),(hx-52,hy-66),(hx+52,hy-66),(hx+46,hy)],3,hexc('6a6e7c'))
    for sx in (-1,1):
        c.fill('ell',(hx+sx*46,hy+4,8,12),ORANGE,ORANGE_S,ORANGE_L,OL,1.1)
        c.fill('ell',(hx+sx*49,hy+4,3,8),ORANGE_S,None,None,None)
def s_music(i,N=24):
    c=Canvas(); c.vgrad((0,0,320,170),hexc('1a1030'),hexc('3a1840'))
    # disco lights
    for k,(x,col) in enumerate(((60,'ff4fa0'),(160,'4fd0ff'),(260,'ffcf40'))):
        on=(i//2+k)%3==0
        c.glow(x,20,40,hexc(col),0.25 if on else 0.08)
    c.fill('poly',[(-2,146),(322,146),(322,172),(-2,172)],hexc('2a1a34'),None,hexc('4a2a54'),OL,0.6)
    bob=ix([0,2,3,2],i%4)
    coon_at(c,120,blink=2,look=(0,0),tail=tail_of(i,N)*2,mouth=1 if (i//4)%2 else 0,arms='hold',headdy=bob,headtilt=ix([0,1,0,-1],(i/2)%4)*2,cheeks=1)
    hx,hy=P(c,120+ix([0,1,0,-1],(i/2)%4)*2,58+bob)
    reset(c)
    # headphones in screen space (scaled)
    c.sc=SC; c.ox=0; c.oy=0
    headphones(c,hx/SC,hy/SC)
    reset(c)
    tembed(c,92,110,0.85,wave=i*0.9)
    for sx in (-1,1): c.fill('ell',(120+sx*28,121,6.5,5.5),DARK,None,DARK_L,OL,1.0)
    notes(c,i,190,90)
    # speaker
    c.fill('poly',[(250,86),(296,86),(296,146),(250,146)],hexc('2a2a32'),hexc('16161c'),hexc('4a4a56'),OL,1)
    for (yy,r) in ((104,10+(i%2)),(132,6+(i%2))): c.fill('ell',(273,yy,r,r),hexc('15151a'),None,hexc('3a3a46'),OL,0.8)
    return c.out()

def card(c,x,y,rot=0):
    w,h=34,22
    pts=[(-w/2,-h/2),(w/2,-h/2),(w/2,h/2),(-w/2,h/2)]
    pts=[(x+px*math.cos(rot)-py*math.sin(rot),y+px*math.sin(rot)+py*math.cos(rot)) for px,py in pts]
    c.fill('poly',pts,hexc('3a7ad8'),hexc('1e4a9a'),hexc('8ab8ff'),OL,1)
    c.fill('poly',[(x-12,y-5),(x-5,y-5),(x-5,y+1),(x-12,y+1)],hexc('e8c060'),None,None,None)
    for r in (4,7,10): c.stroke([(x+4+r*math.cos(a),y+r*math.sin(a)) for a in (-0.8,0,0.8)],1,hexc('ffffff'),curve=False)
def s_nfc(i,N=24):
    c=Canvas(); room_bg(c,i,hexc('1c1a2a'),hexc('2c2638')); window(c,i,moon_at=(280,32)); desk(c)
    look=(0.6,0.9) if i<16 else (0.3,0.2)
    coon_at(c,96,blink=2 if 17<=i<=21 else (1 if i==4 else 0),look=look,tail=tail_of(i,N),arms='hold',mouth=1 if 16<=i<=21 else 0,cheeks=1 if i>=16 else 0)
    reset(c)
    # T-Embed on the desk
    tembed(c,150,118,1.0,wave=i*0.8 if i>=10 else 0)
    # card comes down from above in the right paw's direction
    cy=ix([40,46,52,58,66,74,82,90,96,100,102,102,102,102,102,102,98,90,80,70,60,50,44,40],i)
    cx=196
    card(c,cx,cy,-0.15)
    for sx in (-1,1): c.fill('ell',(96+sx*28,119,6.5,5.5),DARK,None,DARK_L,OL,1.0)
    if 10<=i<=15:
        radio_waves(c,182,110,i-10,-2.6,-0.5,3,5,26,hexc('8ab8ff'))
        c.glow(171,132,14,hexc('50ff90'),0.25)
    if 16<=i<=22: bubble(c,206,18,92,"NFC gelesen!",214,11)
    return c.out()

def tv(c,x,y,t,channel):
    c.fill('poly',[(x-46,y-34),(x+46,y-34),(x+46,y+30),(x-46,y+30)],hexc('22222a'),hexc('101014'),hexc('44444e'),OL,1.2)
    sx0,sy0,sx1,sy1=x-40,y-28,x+40,y+24
    if channel==0:
        cols=['f0f0f0','f0e040','40e0f0','40e040','f040f0','f04040','4040f0']
        w=(sx1-sx0)/7
        for k,cl in enumerate(cols): c.fill('poly',[(sx0+k*w,sy0),(sx0+(k+1)*w,sy0),(sx0+(k+1)*w,sy1),(sx0+k*w,sy1)],hexc(cl),None,None,None)
    elif channel==1:
        c.vgrad((sx0,sy0,sx1,sy1),hexc('4ab0ff'),hexc('d0f0ff'))
        c.fill('poly',[(sx0,sy1-14),(sx1,sy1-18),(sx1,sy1),(sx0,sy1)],hexc('4aa04a'),None,None,None)
        c.fill('ell',(x+20,sy0+12,7,7),hexc('ffe070'),None,None,None)
        # little cartoon fish jumping
        fx=x-20+((t*4)%40); c.fill('ell',(fx,sy1-20-6*math.sin(t),6,3.4),hexc('ff8a1f'),None,None,OL,0.6)
    elif channel==2:
        c.fill('poly',[(sx0,sy0),(sx1,sy0),(sx1,sy1),(sx0,sy1)],hexc('101820'),None,None,None)
        for k in range(10):
            yy=sy0+4+k*5; c.stroke([(sx0+4,yy),(sx0+4+(k*13+t*7)%60,yy)],1.4,hexc('50ff90'),curve=False)
    else:
        r=random.Random(t)
        c.fill('poly',[(sx0,sy0),(sx1,sy0),(sx1,sy1),(sx0,sy1)],hexc('808080'),None,None,None)
        for _ in range(140):
            px,py=r.uniform(sx0,sx1),r.uniform(sy0,sy1); v=r.randint(40,240)
            c.fill('poly',[(px,py),(px+2,py),(px+2,py+1.5),(px,py+1.5)],(v,v,v),None,None,None)
    c.glow(x,y,70,hexc('a0c8ff'),0.08)
    c.stroke([(x-20,y+30),(x-28,y+44)],2.4,hexc('22222a'),curve=False); c.stroke([(x+20,y+30),(x+28,y+44)],2.4,hexc('22222a'),curve=False)
def s_tv(i,N=24,ir=True):
    c=Canvas(); room_bg(c,i,hexc('1a1626'),hexc('282034'))
    c.fill('poly',[(-2,146),(322,146),(322,172),(-2,172)],hexc('3a2e30'),None,hexc('54443e'),OL,0.6)
    # sofa
    c.fill('blob',[[(20,152),(14,92),(40,84),(100,84)],[(100,84),(160,84),(186,92),(180,152)]],hexc('2d5d7c'),hexc('1a3a54'),hexc('4a86b0'),OL,1.2)
    channel=[3,3,0,0,0,0,0,0,1,1,1,1,1,1,1,1,2,2,2,2,2,2,1,1][int(i)] if ir else [1]*N
    channel=channel[i] if not ir else channel
    zap=ir and i in (1,7,15,21)
    coon_at(c,96,blink=2 if (ir and 9<=i<=14) or ((not ir) and 10<=i<=13) else (1 if i==4 else 0),look=(1,-0.2),tail=tail_of(i,N),
            arms='hold',mouth=1 if (9<=i<=14) else 0,cheeks=1)
    reset(c)
    tv(c,256,96,i,channel)
    if ir:
        tembed(c,70,108,0.85,dial=i//2)
        for sx in (-1,1): c.fill('ell',(96+sx*28,119,6.5,5.5),DARK,None,DARK_L,OL,1.0)
        if zap:
            for k in range(9):
                px=130+k*9; py=114-k*1.6
                c.fill('ell',(px,py,1.6,1.6),hexc('ff4040'),None,None,None)
            c.glow(124,115,10,hexc('ff4040'),0.4)
    else:
        # popcorn bowl
        bx,by=P(c,96,118)
        c.fill('blob',[[(bx-24,by-6),(bx-20,by+10),(bx+20,by+10),(bx+24,by-6)]],hexc('e84040'),hexc('a02020'),hexc('ff8080'),OL,1)
        r=random.Random(2)
        for _ in range(16): c.fill('ell',(bx+r.uniform(-20,20),by-6-r.uniform(0,6),3.4,3),hexc('fff4d0'),None,None,OL,0.5)
        for sx in (-1,1): c.fill('ell',(bx+sx*24,by,6.5,5.5),DARK,None,DARK_L,OL,1.0)
    return c.out()

def s_solder(i,N=24):
    c=Canvas(); room_bg(c,i,hexc('1e1a24'),hexc('2e2834')); shelf(c,186,36); desk(c,140,hexc('4a5a4a'))
    c.glow(150,120,60,hexc('fff0c0'),0.10)
    coon_at(c,96,blink=1 if i==9 else 0,look=(0.8,0.9),tail=tail_of(i,N),arms='hold',brow=1,mouth=1 if 18<=i<=22 else 0,cheeks=1 if i>=18 else 0)
    reset(c)
    # goggles
    hx,hy=P(c,96,58)
    for sx in (-1,1): c.fill('ell',(hx+sx*20*SC,hy-2*SC,9.5*SC,9.5*SC),hexc('9adcff'),None,None,OL,1.2)
    c.glow(hx,hy-2,28,hexc('bfe8ff'),0.10)
    c.stroke([(hx-29*SC,hy-2*SC),(hx-10*SC,hy-2*SC)],0.1,OL)
    # PCB on desk
    c.fill('poly',[(146,132),(214,132),(220,142),(140,142)],hexc('2e8a4a'),hexc('1a5a2e'),hexc('5ac07a'),OL,1)
    for k in range(5): c.fill('poly',[(152+k*12,133),(158+k*12,133),(158+k*12,137),(152+k*12,137)],hexc('1a1a20'),None,None,None)
    # soldering iron from right paw
    px,py=P(c,96+20,127)
    tip=(176+math.sin(i*0.7)*2,134)
    c.stroke([(px,py),(tip[0]+14,tip[1]-14)],6,OL,curve=False); c.stroke([(px,py),(tip[0]+14,tip[1]-14)],4,ORANGE,curve=False)
    c.stroke([(tip[0]+14,tip[1]-14),tip],2,hexc('c8ccd4'),curve=False)
    for sx in (-1,1): c.fill('ell',(96+sx*28,119,6.5,5.5),DARK,None,DARK_L,OL,1.0)
    hot=i%6<4
    if hot:
        c.glow(tip[0],tip[1],8,hexc('ffd060'),0.6); c.fill('ell',(tip[0],tip[1],1.6,1.6),hexc('fff0a0'),None,None,None)
    for k in range(3):
        ph=((i/10)+k/3)%1
        x=tip[0]+math.sin(ph*7+k)*5; y=tip[1]-6-ph*50
        c.fill('ell',(x,y,2.5+ph*5,2+ph*4),mix(hexc('c8c8d0'),hexc('2e2834'),ph**0.8),None,None,None)
    # tiny sparks
    if i%3==0:
        for a in (-2.6,-1.9,-1.2): c.stroke([(tip[0],tip[1]),(tip[0]+6*math.cos(a),tip[1]+6*math.sin(a))],1,hexc('ffe080'),curve=False)
    if 18<=i<=22: bubble(c,196,18,94,"Gut gelötet!",206,11)
    return c.out()

def roof(c):
    c.fill('poly',[(-2,150),(322,150),(322,172),(-2,172)],hexc('4a2a2a'),None,hexc('6a3a34'),OL,0.8)
    for x in range(0,330,14): c.stroke([(x,150),(x-4,172)],1,hexc('3a2020'),curve=False)
def s_stars(i,N=24):
    c=Canvas(); night_sky(c,i,hexc('060a1e'),hexc('1c2050'),60,11,(0,0,320,140))
    moon(c,46,30,12)
    # milky way haze
    c.glow(200,40,60,hexc('8a80ff'),0.07)
    roof(c)
    # dish antenna right
    c.stroke([(262,150),(262,108)],3,hexc('2a2a34'),curve=False)
    c.fill('ell',(266,96,22,14,-0.6),hexc('c8ccd8'),hexc('8a90a0'),hexc('f0f4ff'),OL,1.1)
    c.stroke([(266,96),(282,80)],1.6,hexc('2a2a34'),curve=False); c.fill('ell',(282,80,2.4,2.4),ORANGE,None,None,None)
    # shooting star
    if 4<=i<=10:
        ph=(i-4)/6; x=40+ph*170; y=16+ph*40
        c.stroke([(x-30,y-7),(x,y)],1.6,mix(hexc('ffffff'),hexc('101840'),0.6),curve=False)
        c.stroke([(x-10,y-2.3),(x,y)],2.2,hexc('ffffff'),curve=False); c.glow(x,y,8,hexc('ffffff'),0.5)
    # satellite crossing slowly
    sx=330-i*9; sy=56
    c.fill('poly',[(sx-3,sy-2),(sx+3,sy-2),(sx+3,sy+2),(sx-3,sy+2)],hexc('d0d4dc'),None,None,None)
    c.fill('poly',[(sx-11,sy-1.5),(sx-4,sy-1.5),(sx-4,sy+1.5),(sx-11,sy+1.5)],hexc('3a6ad8'),None,None,None)
    c.fill('poly',[(sx+4,sy-1.5),(sx+11,sy-1.5),(sx+11,sy+1.5),(sx+4,sy+1.5)],hexc('3a6ad8'),None,None,None)
    if i%4<2: c.fill('ell',(sx,sy-3,1.2,1.2),hexc('ff5050'),None,None,None)
    if 12<=i<=20: radio_waves(c,282,80,i-12,-2.6,-1.4,3,6,30,hexc('ffb35c'),hexc('101840'))
    look=(0.6,-1) if i<12 else (1,-0.6)
    coon_at(c,120,blink=2 if 6<=i<=9 else (1 if i==22 else 0),look=look,tail=tail_of(i,N),arms='hold',mouth=1 if (6<=i<=9 or 14<=i<=19) else 0,cheeks=1)
    reset(c)
    tembed(c,92,110,0.85,wave=i*0.6 if i>=12 else 0)
    for sx2 in (-1,1): c.fill('ell',(120+sx2*28,121,6.5,5.5),DARK,None,DARK_L,OL,1.0)
    if 14<=i<=20: bubble(c,168,20,82,"Satellit!",178,12)
    return c.out()

def umbrella(c,x,y,r=58):
    pts=[(x-r,y)]+[(x+r*math.cos(a),y-r*0.55*math.sin(a)) for a in [math.pi-k*math.pi/24 for k in range(25)]]
    scal=[]
    for k in range(6):
        x0=x-r+k*2*r/6; x1=x0+2*r/6
        scal+=[(x1,y),((x0+x1)/2,y-6)]
    c.fill('poly',pts+list(reversed(scal)),ORANGE,ORANGE_S,ORANGE_L,OL,1.2)
    for k in range(1,6): c.stroke([(x,y-r*0.55),(x-r+k*2*r/6,y-3)],1,ORANGE_S)
    c.fill('ell',(x,y-r*0.55-2,2.4,2.4),ORANGE_S,None,None,OL,0.6)
def s_rain(i,N=24):
    c=Canvas(); c.vgrad((0,0,320,170),hexc('2a3448'),hexc('4a5468'))
    # city silhouettes
    r=random.Random(5); x=0
    while x<320:
        w=r.uniform(20,40); h=r.uniform(30,70)
        c.fill('poly',[(x,150),(x,150-h),(x+w,150-h),(x+w,150)],hexc('323c50'),None,None,None)
        x+=w+2
    c.fill('poly',[(-2,148),(322,148),(322,172),(-2,172)],hexc('3a4254'),None,hexc('5a6478'),OL,0.6)
    # puddle ripples
    for k in range(3):
        ph=((i/8)+k/3)%1; px=[60,200,280][k]
        c.stroke([(px-12*ph-4,160),(px,160+3*ph),(px+12*ph+4,160),(px+12*ph+4,160)],1,mix(hexc('a8c0e0'),hexc('3a4254'),ph))
    c.stroke([(120,120),(120,30)],2,hexc('2a2a32'),curve=False)
    coon_at(c,120,blink=1 if i==12 else 0,look=(0.5,-0.6),tail=tail_of(i,N),arms='hold',mouth=0,cheeks=0)
    reset(c)
    umbrella(c,120,30)
    c.stroke([(120,120),(120,126),(126,128)],2,hexc('2a2a32'))
    for sx in (-1,1): c.fill('ell',(120+sx*6,119,6.5,5.5),DARK,None,DARK_L,OL,1.0)
    # weather station on a pole
    c.stroke([(262,148),(262,90)],2.4,hexc('2a2a34'),curve=False)
    c.fill('poly',[(240,70),(284,70),(284,94),(240,94)],hexc('20242c'),None,hexc('3a404c'),OL,1)
    c.text(244,73,"12°C",hexc('7ac8ff'),11)
    # wind cups spinning
    for k in range(3):
        a=i*0.9+k*2.09; c.stroke([(262,64),(262+10*math.cos(a),64+3*math.sin(a))],1.2,hexc('c8ccd8'),curve=False)
        c.fill('ell',(262+10*math.cos(a),64+3*math.sin(a),2.2,1.6),hexc('c8ccd8'),None,None,None)
    # rain
    rr=random.Random(1)
    for _ in range(70):
        x0=rr.uniform(-20,330); y0=rr.uniform(0,170); sp=rr.uniform(14,22)
        y=(y0+i*sp)%180-10; x=x0-(y/8)
        if 56<x<184 and y>20: continue
        c.stroke([(x,y),(x-1.5,y+7)],0.9,hexc('a8c0e0'),curve=False)
    return c.out()

def router(c,x,y,t):
    c.fill('poly',[(x-26,y-10),(x+26,y-10),(x+28,y+6),(x-28,y+6)],hexc('e8eaf0'),hexc('a8acb8'),hexc('ffffff'),OL,1)
    for k in range(4): c.fill('ell',(x-14+k*9,y-2,1.6,1.6),hexc('40ff80') if (t+k)%3 else hexc('207040'),None,None,None)
    for sx in (-1,1): c.stroke([(x+sx*20,y-10),(x+sx*24,y-36)],2.4,hexc('2a2a34'),curve=False)
def s_wifi(i,N=24):
    c=Canvas(); room_bg(c,i,hexc('181a2a'),hexc('262a3c')); shelf(c,20,40); desk(c)
    router(c,254,128,i)
    for k in range(3):
        ph=((i/8)+k/3)%1; r=8+ph*40
        c.stroke([(254+r*math.cos(a),110+r*math.sin(a)) for a in [-2.4+k2*0.16 for k2 in range(11)]],1.6,mix(hexc('7ac8ff'),hexc('262a3c'),ph),curve=False)
    found=i>=12
    coon_at(c,110,blink=2 if 14<=i<=18 else (1 if i==5 else 0),look=(0.4,0.9) if not found else (1,0),ear=(3,3) if found else (0,0),
            tail=tail_of(i,N),arms='hold',mouth=1 if found and i<=20 else 0,cheeks=1 if found else 0)
    reset(c)
    tembed(c,82,108,0.85,wave=i*0.8,dial=i if i<12 else 12)
    for sx in (-1,1): c.fill('ell',(110+sx*28,119,6.5,5.5),DARK,None,DARK_L,OL,1.0)
    if found and i<=21: bubble(c,166,22,96,"WLAN gefunden!",176,11)
    return c.out()

def sdcard(c,x,y,cracked=False,s=1.0):
    pts=[(x-10*s,y-14*s),(x+4*s,y-14*s),(x+10*s,y-8*s),(x+10*s,y+14*s),(x-10*s,y+14*s)]
    c.fill('poly',pts,hexc('2a64c8'),hexc('183a80'),hexc('6a9aff'),OL,1)
    for k in range(4): c.fill('poly',[(x-7*s+k*4*s,y-12*s),(x-5*s+k*4*s,y-12*s),(x-5*s+k*4*s,y-6*s),(x-7*s+k*4*s,y-6*s)],hexc('e8c060'),None,None,None)
    c.text(x-7*s,y-2*s,"SD",hexc('ffffff'),8*s)
    if cracked: c.stroke([(x-10*s,y+2*s),(x-3*s,y-1*s),(x+1*s,y+6*s),(x+10*s,y+3*s)],1.4,OL,curve=False)
def plain_room(c,i): room_bg(c,i,hexc('1e1a2a'),hexc('2c2638')); desk(c)
def s_sd(i,N=12,ok=True):
    c=Canvas(); plain_room(c,i); plant(c,282,146,i)
    if ok:
        coon_at(c,120,blink=2 if i%8<6 else 0,arms='up',mouth=1,cheeks=1,tail=tail_of(i,N))
        reset(c)
        x,y=P(c,120,22); sdcard(c,x,y,False,1.2)
        c.glow(x,y,26,hexc('fff0a0'),0.15 if i%2 else 0.07)
        bubble(c,180,26,90,"SD-Karte OK!",190,11)
    else:
        coon_at(c,120,blink=1 if i==6 else 0,look=(0,1),brow=0,arms='hold',mouth=0,tail=tail_of(i,N),sleepy=0.4)
        reset(c)
        x,y=P(c,120,114); sdcard(c,x,y,True,1.1)
        for sx in (-1,1): c.fill('ell',(x+sx*14,y+2,6,5),DARK,None,DARK_L,OL,1.0)
        # sweat drop
        if i%6<4: c.fill('ell',(150,46+i%6,2.2,3.2),hexc('8ad0ff'),None,None,OL,0.6)
        bubble(c,176,24,100,"SD-Karte defekt?",186,11)
    return c.out()
def s_nosd(i,N=12):
    c=Canvas(); plain_room(c,i)
    coon_at(c,96,blink=1 if i==8 else 0,look=[(1,0.4),(1,0.6),(0.6,0.8),(1,0.6)][(i//3)%4],arms='hold',mouth=0,tail=tail_of(i,N),brow=1)
    reset(c)
    tembed(c,150,112,1.2)
    # empty slot highlight on the device side
    c.fill('poly',[(222,118),(228,118),(228,132),(222,132)],hexc('101014'),None,None,OL,0.8)
    # magnifier in paw
    mx,my=192+3*math.sin(i*0.8),104+2*math.cos(i*0.8)
    c.stroke([(124,119),(mx-8,my+8)],3,hexc('5a3a1a'),curve=False)
    c.fill('ell',(mx,my,11,11),hexc('cfe8ff'),None,hexc('ffffff'),OL,1.6)
    for sx in (-1,1): c.fill('ell',(96+sx*28,119,6.5,5.5),DARK,None,DARK_L,OL,1.0)
    bubble(c,170,20,110,"Keine SD-Karte!",182,11)
    return c.out()
def s_battery(i,N=12):
    c=Canvas(); plain_room(c,i)
    coon_at(c,110,blink=1 if (i//3)%2 else 0,sleepy=0.6,arms='hold',mouth=0,tail=0,headdy=3)
    reset(c)
    tembed(c,82,108,0.85)
    for sx in (-1,1): c.fill('ell',(110+sx*28,119,6.5,5.5),DARK,None,DARK_L,OL,1.0)
    # battery icon
    bx,by=214,60
    c.fill('poly',[(bx,by),(bx+56,by),(bx+56,by+26),(bx,by+26)],hexc('2a2a32'),None,None,hexc('d8dce4'),2)
    c.fill('poly',[(bx+56,by+8),(bx+62,by+8),(bx+62,by+18),(bx+56,by+18)],hexc('d8dce4'),None,None,None)
    if i%4<2: c.fill('poly',[(bx+4,by+4),(bx+12,by+4),(bx+12,by+22),(bx+4,by+22)],hexc('ff4040'),None,None,None)
    zzz(c,i*2,150,40)
    bubble(c,196,104,96,"Akku fast leer...",206,11)
    return c.out()
def envelope(c,x,y,open_=0):
    c.fill('poly',[(x-22,y-14),(x+22,y-14),(x+22,y+14),(x-22,y+14)],hexc('fff4e0'),hexc('d8c8a8'),None,OL,1)
    c.stroke([(x-22,y-14),(x,y+2),(x+22,y-14)],1.2,OL,curve=False)
    c.fill('ell',(x,y+1,4,4),hexc('d8342c'),None,None,OL,0.6)
def s_mail(i,N=12):
    c=Canvas(); plain_room(c,i); window(c,i,moon_at=(278,32))
    coon_at(c,110,blink=2 if i>=6 else 0,look=(0,0.6),arms='up' if i>=6 else 'hold',mouth=1 if i>=6 else 0,cheeks=1,tail=tail_of(i,N))
    reset(c)
    if i>=6:
        x,y=P(c,110,22); envelope(c,x,y)
        for k in range(4):
            a=k*1.57+i*0.4; c.fill('ell',(x+30*math.cos(a),y+18*math.sin(a),1.6,1.6),hexc('ffe080'),None,None,None)
    else:
        fy=-10+i*20; envelope(c,170,fy)
    if i>=6: bubble(c,176,64,96,"Post für dich!",186,11)
    return c.out()
def s_url(i,N=12):
    c=Canvas(); plain_room(c,i)
    coon_at(c,90,blink=1 if i==9 else 0,look=(1,-0.2),arms='wave' if i%4<2 else 'wave2',mouth=1,cheeks=1,tail=tail_of(i,N))
    reset(c)
    # sign board
    c.fill('poly',[(170,38),(312,38),(312,104),(170,104)],hexc('fff4e6'),hexc('e0cdb8'),None,OL,1.2)
    c.stroke([(241,104),(241,146)],3,hexc('5a3a1a'),curve=False)
    c.text(178,44,"Handbuch & Updates:",hexc('2a1a10'),9)
    c.text(178,60,"github.com/",hexc('c25a0c'),10)
    c.text(178,74,"dhartmann1979/",hexc('c25a0c'),10)
    c.text(178,88,"FlipperZeroESP32Port",hexc('c25a0c'),8.4)
    return c.out()

def s_nodb(i,N=12):
    c=Canvas(); plain_room(c,i); plant(c,282,146,i)
    coon_at(c,120,blink=1 if i==7 else 0,look=[(0.6,0.8),(-0.6,0.8)][(i//4)%2],arms='hold',mouth=0,tail=tail_of(i,N),brow=1)
    reset(c)
    x,y=P(c,120,114); sdcard(c,x,y,False,1.1)
    for sx in (-1,1): c.fill('ell',(x+sx*14,y+2,6,5),DARK,None,DARK_L,OL,1.0)
    for k in range(3):
        ph=((i/6)+k/3)%1
        c.text(150+k*12,40-ph*20,"?",mix(ORANGE_L,hexc('2c2638'),ph),14)
    bubble(c,170,74,110,"Dateien fehlen!",180,11)
    return c.out()
