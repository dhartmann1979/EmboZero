from coon import *
import random
def bubble(c,x,y,w,text,tail_x,size=11,h=24,tail_dir=1):
    from PIL import ImageFont
    tw=ImageFont.truetype(FONT,size*SS).getlength(text)/SS
    w=max(w,tw+13)
    if x+w>316: x=316-w
    x0,y0=x,y
    c.fill('blob',[[(x0+4,y0),(x0+w-4,y0),(x0+w,y0),(x0+w,y0+4)],[(x0+w,y0+4),(x0+w,y0+h-4),(x0+w,y0+h),(x0+w-4,y0+h)],
                   [(x0+w-4,y0+h),(tail_x+10,y0+h),(tail_x+4,y0+h+2),(tail_x-6*tail_dir,y0+h+9)],[(tail_x-6*tail_dir,y0+h+9),(tail_x,y0+h+2),(tail_x-2,y0+h),(x0+4,y0+h)],
                   [(x0+4,y0+h),(x0,y0+h),(x0,y0+h-4),(x0,y0+4)],[(x0,y0+4),(x0,y0),(x0+4,y0),(x0+4,y0)]],hexc('fff4e6'),hexc('e0cdb8'),None,OL,1)
    c.text(x0+6,y0+(h-size)/2-1.5,text,hexc('2a1a10'),size)
def night_sky(c,t,top=hexc('0b1026'),bot=hexc('2a2350'),stars=30,seed=1,area=(0,0,320,110)):
    c.vgrad((0,0,320,170),top,bot)
    r=random.Random(seed)
    for _ in range(stars):
        x,y=r.uniform(area[0],area[2]),r.uniform(area[1],area[3]); ph=r.randint(0,7)
        tw=((t+ph)%8)<5; z=r.choice([0.45,0.6,0.8])
        c.fill('ell',(x,y,z*(1.3 if tw else 0.8),z*(1.3 if tw else 0.8)),hexc('ffffff') if tw else hexc('9fa6c8'),None,None,None)
def moon(c,x,y,r=11):
    c.glow(x,y,r*2.6,hexc('fff3c4'),0.18)
    c.fill('ell',(x,y,r,r),hexc('f6ecc8'),hexc('d9c894'),None,None)
    for (a,b,rr) in ((-3,-2,2.4),(4,3,1.6),(-1,5,1.2)): c.fill('ell',(x+a,y+b,rr,rr),hexc('e2d4a4'),None,None,None)
def room_bg(c,t,wall0=hexc('231b2c'),wall1=hexc('34283c')):
    c.vgrad((0,0,320,170),wall0,wall1)
    # wallpaper subtle stripes
    for x in range(0,320,16): c.fill('poly',[(x,0),(x+1,0),(x+1,146),(x,146)],mix(wall0,wall1,0.6),None,None,None)
def desk(c,y=146,col=hexc('6b4a33')):
    c.fill('poly',[(-2,y),(322,y),(322,172),(-2,172)],col,mix(col,(0,0,0),0.35),mix(col,(255,255,255),0.2),OL,0.8,sd=(0,3))
    c.fill('poly',[(-2,y),(322,y),(322,y+2.5),(-2,y+2.5)],mix(col,(255,255,255),0.25),None,None,None)
def window(c,t,x0=200,y0=14,x1=300,y1=92,moon_at=(276,34)):
    c.fill('poly',[(x0-3,y0-3),(x1+3,y0-3),(x1+3,y1+3),(x0-3,y1+3)],hexc('4a3828'),None,hexc('6e5640'),OL,0.8)
    c.vgrad((x0,y0,x1,y1),hexc('0b1430'),hexc('1e2a50'))
    r=random.Random(4)
    for _ in range(14):
        x,y=r.uniform(x0+4,x1-4),r.uniform(y0+4,y1-4); tw=(t+int(x))%6<3
        c.fill('ell',(x,y,0.7 if tw else 0.45,0.7 if tw else 0.45),hexc('ffffff'),None,None,None)
    if moon_at: moon(c,*moon_at,r=8)
    mx=(x0+x1)/2; my=(y0+y1)/2
    c.fill('poly',[(x0,my-1),(x1,my-1),(x1,my+1),(x0,my+1)],hexc('4a3828'),None,None,None)
    c.fill('poly',[(mx-1,y0),(mx+1,y0),(mx+1,y1),(mx-1,y1)],hexc('4a3828'),None,None,None)
def shelf(c,x=14,y=40):
    c.fill('poly',[(x,y),(x+106,y),(x+106,y+4),(x,y+4)],hexc('5a3f2c'),hexc('3a281c'),None,OL,0.8)
    books=[(6,16,'8c4b2a'),(17,20,'2d5d7c'),(26,12,'6c7a3a'),(36,18,'7a3d5c')]
    for (bx,h,cl) in books: c.fill('poly',[(x+bx,y-h),(x+bx+9,y-h),(x+bx+9,y),(x+bx,y)],hexc(cl),None,mix(hexc(cl),(255,255,255),0.25),OL,0.6)
    c.fill('ell',(x+82,y-6,7,6),hexc('d4a24a'),hexc('9a7025'),None,OL,0.6)
    c.fill('poly',[(x+56,y-10),(x+70,y-10),(x+70,y),(x+56,y)],hexc('3c3f46'),None,None,OL,0.6)
    c.fill('ell',(x+63,y-5,2,2),ORANGE,None,None,None)
def plant(c,x,y,t=0):
    c.fill('poly',[(x-9,y-14),(x+9,y-14),(x+7,y),(x-7,y)],hexc('b4562e'),hexc('7c3518'),hexc('d87a4c'),OL,0.8)
    for k,(a,l) in enumerate(((-0.6,22),(0,28),(0.6,22),(-1.1,16),(1.1,16))):
        sw=math.sin(t*0.5+k)*0.06
        tx,ty=x+math.sin(a+sw)*l,y-14-math.cos(a+sw)*l
        c.fill('blob',[[(x,y-14),(x+(tx-x)*0.3-4,y-14+(ty-y+14)*0.5),(tx-2,ty+2),(tx,ty)],[(tx,ty),(tx+2,ty+2),(x+(tx-x)*0.3+4,y-14+(ty-y+14)*0.5),(x,y-14)]],hexc('4f9a4a'),hexc('2f6a2e'),hexc('7ccc6a'),OL,0.7)
def zzz(c,t,x,y):
    for k in range(3):
        ph=((t*0.25+k/3)%1)
        size=10+ph*10; xx=x+ph*22+math.sin(ph*6)*3; yy=y-ph*44
        col=mix(hexc('e8ecff'),hexc('231b2c'),ph**2.5)
        c.text(xx,yy,'z',col,size)
def notes(c,t,x,y):
    for k in range(3):
        ph=((t/8+k/3)%1)
        xx=x+k*14+math.sin(ph*6.28)*5; yy=y-ph*40
        col=mix(ORANGE_L,hexc('2a2030'),ph**1.5)
        c.fill('ell',(xx,yy,3.2,2.4,-0.4),col,None,None,None); c.stroke([(xx+2.8,yy),(xx+2.8,yy-10)],1,col,curve=False)
        c.stroke([(xx+2.8,yy-10),(xx+7,yy-7)],1,col,curve=False)
def radio_waves(c,cx,cy,t,a0,a1,n=3,speed=7,maxr=40,col=ORANGE_L,bg=hexc('2a2030'),w=1.4):
    for k in range(n):
        r=((t*speed+k*maxr/n)%maxr)+5
        pts=[(cx+r*math.cos(a),cy+r*math.sin(a)) for a in [a0+(a1-a0)*i/10 for i in range(11)]]
        c.stroke(pts,w,mix(col,bg,(r/(maxr+6))**1.3),curve=False)
