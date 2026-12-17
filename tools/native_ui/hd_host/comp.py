import sys, numpy as np
from PIL import Image
FIELD=np.array((0x0B,0x07,0x04),float); INK=np.array((0xFF,0x8A,0x1F),float)
def bg():
    # profile gradient like nui_draw_background: field -> mix(field, ink, 22/255)
    top=FIELD; bot=FIELD+(INK-FIELD)*22/255
    t=np.linspace(0,1,170)[:,None,None]
    return np.broadcast_to(top+(bot-top)*t,(170,320,3)).copy()
def classic(name):
    m=np.array(Image.open(name+'_mono.pbm')).astype(float)/255
    # area-weighted 128x64 -> 312x156 at (4,7)
    big=np.kron(m,np.ones((39,39)))  # 128*39=4992 = 312*16 ; 64*39 = 2496 = 156*16
    cov=big.reshape(156,16,312,16).mean(axis=(1,3))
    a=np.zeros((170,320)); a[7:163,4:316]=cov
    return a
def hd(name): return np.array(Image.open(name+'_hd.pgm')).astype(float)/255
import os
SPR=os.environ.get('SPRITES','sprites')
OY=int(os.environ.get('OY','7'))
BAR=os.environ.get('BAR')  # PNG of the HD status bar strip, pasted on top
def render(a,name=None):
    b=bg()
    if name and os.path.exists(name+'_sprites.txt'):
        for line in open(name+'_sprites.txt'):
            n,x,y=line.split(); x=int(x); y=int(y)
            sp=np.asarray(Image.open(f'{SPR}/{n}.png')).astype(float)
            X=round(4+x*2.4375); Y=round(OY+y*2.4375); h,w=sp.shape[:2]
            h=min(h,170-Y); w=min(w,320-X)
            al=sp[:h,:w,3:4]/255
            b[Y:Y+h,X:X+w]=b[Y:Y+h,X:X+w]*(1-al)+sp[:h,:w,:3]*al
    out=b+(INK-b)*a[:,:,None]
    im=Image.fromarray(np.clip(out+0.5,0,255).astype(np.uint8))
    if BAR: im.paste(Image.open(BAR).convert('RGB'),(0,0))
    return im
if __name__=='__main__':
    n=sys.argv[1]
    render(classic(n)).save(n+'_classic.png'); render(hd(n),n).save(n+'_hdr.png')
