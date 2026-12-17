import numpy as np, struct
def to565s(im):
    a=np.asarray(im).astype(np.uint32)
    v=((a[...,0]>>3)<<11)|((a[...,1]>>2)<<5)|(a[...,2]>>3)
    s=((v&0xff)<<8)|(v>>8)
    return s.astype(np.uint16)
def rle(px):
    px=list(px); out=bytearray(); i=0; n=len(px); lit=[]
    def flush():
        nonlocal lit, out
        while lit:
            ch=lit[:128]; lit=lit[128:]
            out.append(len(ch)-1)
            for v in ch: out+=struct.pack('<H',v)
    while i<n:
        j=i
        while j<n and px[j]==px[i] and j-i<130: j+=1
        if j-i>=3:
            flush(); out.append(0x80+(j-i-3)); out+=struct.pack('<H',px[i]); i=j
        else:
            lit.append(px[i]); i+=1
    flush(); return bytes(out)
def regions(d,grow=6,maxr=8):
    """bounding boxes of changed areas (merged when close)"""
    from scipy import ndimage
    if not d.any(): return []
    dl=ndimage.binary_dilation(d,iterations=grow)
    lab,nl=ndimage.label(dl)
    boxes=[]
    for sl in ndimage.find_objects(lab):
        y0,y1=sl[0].start,sl[0].stop; x0,x1=sl[1].start,sl[1].stop
        sub=d[y0:y1,x0:x1]; ys,xs=np.where(sub)
        boxes.append([x0+xs.min(),y0+ys.min(),x0+xs.max()+1,y0+ys.max()+1])
    # merge until <= maxr, merging pair with smallest area growth
    def area(b): return (b[2]-b[0])*(b[3]-b[1])
    while len(boxes)>maxr:
        best=None
        for i in range(len(boxes)):
            for j in range(i+1,len(boxes)):
                a,b=boxes[i],boxes[j]; u=[min(a[0],b[0]),min(a[1],b[1]),max(a[2],b[2]),max(a[3],b[3])]
                g=area(u)-area(a)-area(b)
                if best is None or g<best[0]: best=(g,i,j,u)
        _,i,j,u=best; boxes=[b for k,b in enumerate(boxes) if k not in (i,j)]+[u]
    return [tuple(int(v) for v in b) for b in boxes]
def encode(frames):
    """frames: list of PIL RGB (already RGB565-quantized) -> TCA1 bytes"""
    F=np.stack([to565s(f) for f in frames])  # n,h,w
    n,h,w=F.shape
    # base = per-pixel most common value
    srt=np.sort(F,axis=0)
    # mode via run lengths: pick value with max count along axis
    base=F[0].copy(); best=np.zeros((h,w),np.int32)
    for k in range(n):
        cnt=(F==F[k]).sum(axis=0)
        upd=cnt>best; base[upd]=F[k][upd]; best[upd]=cnt[upd]
    chunks=[]; entries=[]
    hdr_len=20+16*n
    off=hdr_len
    bdata=rle(base.ravel()); base_off=off; chunks.append(bdata); off+=len(bdata)
    for k in range(n):
        d=F[k]!=base
        rects=regions(d)
        blob=bytearray(struct.pack('<H',len(rects)))
        datas=[]
        for (x0,y0,x1,y1) in rects:
            dd=rle(F[k][y0:y1,x0:x1].ravel()); datas.append(dd)
            blob+=struct.pack('<HHHHI',x0,y0,x1-x0,y1-y0,len(dd))
        for dd in datas: blob+=dd
        entries.append((off,len(blob))); chunks.append(bytes(blob)); off+=len(blob)
    out=bytearray(b'TCA2')+struct.pack('<HHHHII',w,h,n,0,base_off,len(bdata))
    for e in entries: out+=struct.pack('<IIII',e[0],e[1],0,0)
    for c in chunks: out+=c
    return bytes(out)
def decode(buf):
    """reference decoder (mirrors the firmware) -> list of uint16 frames"""
    w,h,n=struct.unpack_from('<HHH',buf,4); bo,bs=struct.unpack_from('<II',buf,12)
    def dec(off,size,cnt):
        p=off; end=off+size; out=[]
        while len(out)<cnt:
            c=buf[p]; p+=1
            if c>=0x80: v=struct.unpack_from('<H',buf,p)[0]; p+=2; out+=[v]*(c-0x80+3)
            else: out+=list(struct.unpack_from('<%dH'%(c+1),buf,p)); p+=2*(c+1)
        assert p<=end and len(out)==cnt
        return np.array(out,np.uint16)
    base=dec(bo,bs,w*h).reshape(h,w); res=[]
    for k in range(n):
        o,s,_,_=struct.unpack_from('<IIII',buf,20+16*k)
        f=base.copy(); nr=struct.unpack_from('<H',buf,o)[0]; p=o+2+12*nr
        for r in range(nr):
            x,y,ww,hh,ln=struct.unpack_from('<HHHHI',buf,o+2+12*r)
            f[y:y+hh,x:x+ww]=dec(p,ln,ww*hh).reshape(hh,ww); p+=ln
        res.append(f)
    return res
