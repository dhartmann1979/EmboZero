from PIL import Image, ImageDraw, ImageFilter, ImageChops, ImageFont
import math
W,H=320,170; SS=4
FONT='/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
def hexc(h): h=h.lstrip('#'); return tuple(int(h[i:i+2],16) for i in (0,2,4))
def mix(a,b,t): return tuple(round(a[i]+(b[i]-a[i])*t) for i in range(3))
def bez(pts,n=20):
    out=[]
    for k in range(n+1):
        t=k/n; q=list(pts)
        while len(q)>1: q=[(a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t) for a,b in zip(q,q[1:])]
        out.append(q[0])
    return out
def blobpts(segs):
    pts=[]
    for s in segs: pts+=bez(s,18)[:-1]
    return pts
class Canvas:
    def __init__(s,w=W,h=H,bg=(0,0,0),ox=0,oy=0,sc=1.0):
        s.w,s.h=w,h; s.im=Image.new('RGB',(w*SS,h*SS),bg); s.ox,s.oy,s.sc=ox,oy,sc
    def T(s,p): return ((p[0]*s.sc+s.ox)*SS,(p[1]*s.sc+s.oy)*SS)
    def mask(s): m=Image.new('L',s.im.size,0); return m,ImageDraw.Draw(m)
    def shp(s,kind,data):
        m,d=s.mask()
        if kind=='poly': d.polygon([s.T(p) for p in data],fill=255)
        elif kind=='ell':
            cx,cy,rx,ry=data[:4]; rot=data[4] if len(data)>4 else 0
            pts=[(cx+rx*math.cos(t)*math.cos(rot)-ry*math.sin(t)*math.sin(rot),cy+rx*math.cos(t)*math.sin(rot)+ry*math.sin(t)*math.cos(rot)) for t in [k*2*math.pi/72 for k in range(72)]]
            d.polygon([s.T(p) for p in pts],fill=255)
        elif kind=='blob': d.polygon([s.T(p) for p in blobpts(data)],fill=255)
        elif kind=='line':
            pts,w=data; d.line([s.T(p) for p in pts],fill=255,width=max(1,int(w*s.sc*SS)),joint='curve')
            r=w*s.sc*SS/2
            for p in (pts[0],pts[-1]):
                x,y=s.T(p); d.ellipse((x-r,y-r,x+r,y+r),fill=255)
        return m
    def paint(s,m,col): s.im.paste(col,(0,0),m)
    def fill(s,kind,data,base,shade=None,light=None,ol=(30,24,28),olw=1.3,sd=(3,4),clip=None):
        m=s.shp(kind,data)
        if clip is not None: m=ImageChops.multiply(m,clip)
        bb=m.getbbox()
        if not bb: return m
        pad=int(max(olw,1)*s.sc*SS)+int(max(sd)*s.sc*SS)+12
        box=(max(0,bb[0]-pad),max(0,bb[1]-pad),min(m.width,bb[2]+pad),min(m.height,bb[3]+pad))
        mc=m.crop(box)
        def paint(mask,col): s.im.paste(col,box,mask)
        if ol is not None and olw>0:
            k=int(olw*s.sc*SS)*2+1
            paint(mc.filter(ImageFilter.MaxFilter(k)),ol)
        paint(mc,base)
        if shade is not None:
            dx,dy=sd[0]*s.sc*SS,sd[1]*s.sc*SS
            sh=ImageChops.subtract(mc,ImageChops.offset(mc,-int(dx),-int(dy)))
            paint(ImageChops.multiply(sh.filter(ImageFilter.GaussianBlur(2*s.sc*SS)),mc),shade)
        if light is not None:
            dx,dy=sd[0]*s.sc*SS*0.6,sd[1]*s.sc*SS*0.6
            li=ImageChops.subtract(mc,ImageChops.offset(mc,int(dx),int(dy)))
            paint(ImageChops.multiply(li.filter(ImageFilter.GaussianBlur(1.5*s.sc*SS)),mc).point(lambda v:int(v*0.8)),light)
        return m
    def stroke(s,pts,w,col,curve=True):
        if curve and len(pts)==4: pts=bez(pts,24)
        s.paint(s.shp('line',(pts,w)),col)
    def text(s,x,y,t,col,size):
        d=ImageDraw.Draw(s.im); X,Y=s.T((x,y)); d.text((X,Y),t,fill=col,font=ImageFont.truetype(FONT,int(size*s.sc*SS)))
    def vgrad(s,box,c0,c1):
        x0,y0,x1,y1=box; d=ImageDraw.Draw(s.im)
        Y0,Y1=int(s.T((0,y0))[1]),int(s.T((0,y1))[1])
        for y in range(Y0,Y1):
            d.line([(s.T((x0,0))[0],y),(s.T((x1,0))[0],y)],fill=mix(c0,c1,(y-Y0)/max(1,Y1-Y0)))
    def glow(s,cx,cy,r,col,a=0.5):
        m,d=s.mask(); X,Y=s.T((cx,cy)); R=r*s.sc*SS
        d.ellipse((X-R,Y-R,X+R,Y+R),fill=int(255*a)); s.paint(m.filter(ImageFilter.GaussianBlur(R*0.5)),col)
    def out(s):
        g=s.im.resize((s.w,s.h),Image.LANCZOS)
        # quantize to RGB565
        return rgb565(g)
BAYER=[[0,8,2,10],[12,4,14,6],[3,11,1,9],[15,7,13,5]]
def rgb565(im):
    import numpy as np
    a=np.asarray(im).astype(np.float32)
    h,w,_=a.shape
    t=np.array(BAYER,dtype=np.float32)/16.0-0.5
    t=np.tile(t,(h//4+1,w//4+1))[:h,:w]
    r=np.clip(np.floor(a[...,0]/255*31+0.5+t*0.9),0,31); g=np.clip(np.floor(a[...,1]/255*63+0.5+t*0.9),0,63); b=np.clip(np.floor(a[...,2]/255*31+0.5+t*0.9),0,31)
    out=np.stack([r*255/31,g*255/63,b*255/31],-1).round().astype(np.uint8)
    return Image.fromarray(out,'RGB')
def _old_rgb565(im):
    r,g,b=im.split()
    r=r.point(lambda v:(v>>3)*255//31); g=g.point(lambda v:(v>>2)*255//63); b=b.point(lambda v:(v>>3)*255//31)
    return Image.merge('RGB',(r,g,b))
def save_gif(frames,path,ms=150,zoom=2):
    imgs=[f.resize((f.width*zoom,f.height*zoom),Image.LANCZOS) if zoom!=1 else f for f in frames]
    pal=[i.quantize(colors=255,method=Image.Quantize.MEDIANCUT,dither=Image.Dither.NONE) for i in imgs]
    pal[0].save(path,save_all=True,append_images=pal[1:],duration=ms,loop=0)
