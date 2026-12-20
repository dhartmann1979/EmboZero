# Vector colour icons, drawn 8x supersampled then box-downscaled (anti-aliased RGBA)
from PIL import Image, ImageDraw
import math
A1=(255,196,107); A2=(255,138,31); RED=(224,68,27); DARK=(30,16,6); WHITE=(255,244,232)
def grad(size,c1,c2):
    g=Image.new('RGBA',(size,size)); p=g.load()
    for y in range(size):
        t=y/(size-1); c=tuple(int(c1[i]+(c2[i]-c1[i])*t) for i in range(3))+(255,)
        for x in range(size): p[x,y]=c
    return g
def make(fn,px,c1=A1,c2=A2):
    S=8; n=px*S
    mask=Image.new('L',(n,n),0); acc=Image.new('L',(n,n),0)
    fn(ImageDraw.Draw(mask),ImageDraw.Draw(acc),n)
    base=grad(n,c1,c2); out=Image.new('RGBA',(n,n),(0,0,0,0)); out.paste(base,(0,0),mask)
    out.paste(Image.new('RGBA',(n,n),RED+(255,)),(0,0),acc)
    return out.resize((px,px),Image.BOX)
def W(n,f): return max(1,int(n*f))
def arc(d,cx,cy,r,a0,a1,w): d.arc((cx-r,cy-r,cx+r,cy+r),a0,a1,fill=255,width=w)
def subghz(d,a,n):
    w=W(n,.075); cx=n/2; cy=n*.38
    d.ellipse((cx-n*.09,cy-n*.09,cx+n*.09,cy+n*.09),fill=255)
    d.rounded_rectangle((cx-w/2,cy,cx+w/2,n*.86),radius=w/2,fill=255)
    d.rounded_rectangle((n*.32,n*.82,n*.68,n*.9),radius=w/2,fill=255)
    for r in (.2,.33): arc(d,cx,cy,n*r,-50,50,w); arc(d,cx,cy,n*r,130,230,w)
def nfc(d,a,n):
    w=W(n,.07); d.rounded_rectangle((n*.1,n*.22,n*.72,n*.8),radius=n*.1,outline=255,width=w)
    d.line([(n*.26,n*.66),(n*.26,n*.36),(n*.52,n*.66),(n*.52,n*.36)],fill=255,width=w,joint='curve')
    for r in (.16,.27): arc(d,n*.66,n*.51,n*r,-40,40,w)
def infrared(d,a,n):
    w=W(n,.07); d.rounded_rectangle((n*.32,n*.34,n*.68,n*.92),radius=n*.1,outline=255,width=w)
    d.ellipse((n*.43,n*.45,n*.57,n*.59),fill=255)
    for i,yy in enumerate((.68,.79)):
        for xx in (.42,.58): d.ellipse((n*xx-n*.035,n*yy-n*.035,n*xx+n*.035,n*yy+n*.035),fill=255)
    for r in (.14,.25): arc(d,n*.5,n*.34,n*r,235,305,w)
    a.ellipse((n*.45,n*.24,n*.55,n*.32),fill=255)
def rfid(d,a,n):
    w=W(n,.065)
    for k in (.1,.2,.3): d.rounded_rectangle((n*k,n*k,n*(1-k),n*(1-k)),radius=n*(.2-k*.3),outline=255,width=w)
    a.ellipse((n*.43,n*.43,n*.57,n*.57),fill=255)
def ibutton(d,a,n):
    w=W(n,.07); d.ellipse((n*.18,n*.1,n*.82,n*.74),outline=255,width=w); d.ellipse((n*.34,n*.26,n*.66,n*.58),fill=255)
    d.rounded_rectangle((n*.45,n*.72,n*.55,n*.92),radius=2,fill=255); d.rounded_rectangle((n*.32,n*.86,n*.68,n*.94),radius=3,fill=255)
def badusb(d,a,n):
    w=W(n,.07); d.rounded_rectangle((n*.28,n*.06,n*.72,n*.3),radius=n*.04,outline=255,width=w)
    d.rounded_rectangle((n*.2,n*.3,n*.8,n*.9),radius=n*.14,fill=255)
    for xx in (.38,.62): a.ellipse((n*xx-n*.07,n*.48,n*xx+n*.07,n*.62),fill=255)
    a.rounded_rectangle((n*.36,n*.72,n*.64,n*.78),radius=3,fill=255)
def gpio(d,a,n):
    w=W(n,.07); d.rounded_rectangle((n*.18,n*.22,n*.82,n*.78),radius=n*.1,outline=255,width=w)
    for i in range(5):
        x=n*(.26+i*.12); d.rounded_rectangle((x-w/2,n*.06,x+w/2,n*.22),radius=w/2,fill=255); d.rounded_rectangle((x-w/2,n*.78,x+w/2,n*.94),radius=w/2,fill=255)
    a.ellipse((n*.28,n*.32,n*.4,n*.44),fill=255)
def apps(d,a,n):
    for i in range(2):
        for j in range(2):
            x=n*(.1+i*.44); y=n*(.1+j*.44)
            (a if (i,j)==(1,0) else d).rounded_rectangle((x,y,x+n*.36,y+n*.36),radius=n*.1,fill=255)
def settings(d,a,n):
    cx=cy=n/2
    for k in range(8):
        t=k*math.pi/4; pts=[]
        for dt,r in ((-.2,.3),(-.12,.46),(.12,.46),(.2,.3)):
            pts.append((cx+n*r*math.cos(t+dt),cy+n*r*math.sin(t+dt)))
        d.polygon(pts,fill=255)
    d.ellipse((cx-n*.33,cy-n*.33,cx+n*.33,cy+n*.33),fill=255); d.ellipse((cx-n*.14,cy-n*.14,cx+n*.14,cy+n*.14),fill=0)
def files(d,a,n):
    d.rounded_rectangle((n*.08,n*.2,n*.5,n*.4),radius=n*.06,fill=255)
    d.rounded_rectangle((n*.08,n*.3,n*.92,n*.84),radius=n*.08,fill=255)
def clock(d,a,n):
    w=W(n,.07); d.ellipse((n*.1,n*.1,n*.9,n*.9),outline=255,width=w)
    d.line([(n*.5,n*.26),(n*.5,n*.5),(n*.67,n*.6)],fill=255,width=w,joint='curve'); a.ellipse((n*.45,n*.45,n*.55,n*.55),fill=255)
def u2f(d,a,n):
    w=W(n,.08); d.ellipse((n*.12,n*.12,n*.5,n*.5),outline=255,width=w)
    d.line([(n*.44,n*.44),(n*.86,n*.86)],fill=255,width=w); d.line([(n*.7,n*.7),(n*.82,n*.58)],fill=255,width=w); d.line([(n*.78,n*.78),(n*.9,n*.66)],fill=255,width=w)
    a.ellipse((n*.24,n*.24,n*.38,n*.38),fill=255)
def remote(d,a,n):
    w=W(n,.07); d.rounded_rectangle((n*.28,n*.08,n*.72,n*.92),radius=n*.12,outline=255,width=w)
    a.ellipse((n*.42,n*.2,n*.58,n*.36),fill=255)
    for yy in (.5,.64,.78):
        for xx in (.41,.59): d.ellipse((n*xx-n*.04,n*yy-n*.04,n*xx+n*.04,n*yy+n*.04),fill=255)
def debug(d,a,n):
    w=W(n,.07); d.ellipse((n*.3,n*.3,n*.7,n*.88),fill=255); d.ellipse((n*.36,n*.12,n*.64,n*.36),fill=255)
    d.line([(n*.5,n*.38),(n*.5,n*.86)],fill=0,width=w)
    for yy in (.45,.6,.75):
        d.line([(n*.3,n*yy),(n*.12,n*(yy-.06))],fill=255,width=w); d.line([(n*.7,n*yy),(n*.88,n*(yy-.06))],fill=255,width=w)
    a.ellipse((n*.42,n*.18,n*.5,n*.26),fill=255)
def streaming(d,a,n):
    w=W(n,.07); d.rounded_rectangle((n*.08,n*.14,n*.92,n*.72),radius=n*.1,outline=255,width=w)
    d.rounded_rectangle((n*.3,n*.82,n*.7,n*.9),radius=w/2,fill=255)
    a.polygon([(n*.42,n*.3),(n*.42,n*.56),(n*.64,n*.43)],fill=255)
def embo(d,a,n):
    # Embo the raccoon: pointed ears, fluffy cheeks, dark eye mask, bright nose
    d.polygon([(n*.1,n*.44),(n*.16,n*.08),(n*.42,n*.28)],fill=255)
    d.polygon([(n*.9,n*.44),(n*.84,n*.08),(n*.58,n*.28)],fill=255)
    d.ellipse((n*.14,n*.2,n*.86,n*.78),fill=255)
    d.polygon([(n*.12,n*.5),(n*.02,n*.68),(n*.2,n*.7),(n*.5,n*.94),(n*.8,n*.7),(n*.98,n*.68),(n*.88,n*.5)],fill=255)
    d.polygon([(n*.19,n*.34),(n*.2,n*.19),(n*.31,n*.28)],fill=0)
    d.polygon([(n*.81,n*.34),(n*.8,n*.19),(n*.69,n*.28)],fill=0)
    d.polygon([(n*.08,n*.56),(n*.2,n*.44),(n*.42,n*.46),(n*.5,n*.54),(n*.58,n*.46),(n*.8,n*.44),(n*.92,n*.56),(n*.76,n*.66),(n*.56,n*.62),(n*.5,n*.66),(n*.44,n*.62),(n*.24,n*.66)],fill=0)
    d.ellipse((n*.27,n*.49,n*.37,n*.59),fill=255); d.ellipse((n*.63,n*.49,n*.73,n*.59),fill=255)
    a.ellipse((n*.42,n*.72,n*.58,n*.82),fill=255)
ICONS={'Sub-GHz':subghz,'RFID 125kHz':rfid,'NFC':nfc,'Infrared':infrared,'iButton':ibutton,'Bad USB':badusb,
'U2F':u2f,'GPIO':gpio,'Apps':apps,'Files':files,'Clock':clock,'Sub-GHz Remote':remote,'Settings':settings,'Debug':debug,'Streaming':streaming,'Embo':embo}
