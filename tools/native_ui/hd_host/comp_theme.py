import sys, numpy as np
from PIL import Image, ImageDraw, ImageFont
FIELD=np.array((20,17,15)); INK=np.array((243,237,228))
ACC={'subghz':(242,140,40),'nfc':(52,184,168),'rfid':(160,128,220),'ir':(232,96,76),'ble':(84,146,236),'wifi':(104,190,110),'gpio':(224,182,64)}
def comp(name, acc, theme=True, prof=(242,140,40)):
    cov=np.asarray(Image.open(name+'_hd.pgm'),np.float32)[...,None]/255
    if not theme:
        out=FIELD*(1-cov)+np.array(prof)*cov
    else:
        m=np.asarray(Image.open(name+'_acc.pgm'))[...,None]>0
        ink=np.where(m,np.array(acc),INK)
        out=FIELD*(1-cov)+ink*cov
        bar=(cov[:,:3,0]==0)
        out[:,:3][bar]=acc
    return Image.fromarray(out.astype(np.uint8)).resize((640,340),Image.NEAREST)
FD='/home/user/flipperzeroesp32port/studio/assets/fonts/'
f=ImageFont.truetype(FD+'IBMPlexSans-600.ttf',18)
rows=[('s_receiver','subghz','Sub-GHz: Empfangene Signale'),('s_dialog','ir','Dialog (Infrarot)'),('s_byteinput','rfid','Hex-Eingabe (RFID)'),('s_textinput','ble','Tastatur (Bluetooth)'),('s_scanning','subghz','Sub-GHz: Suche'),('s_nfcread','nfc','NFC lesen')]
W=24+2*(640+24); H=60+len(rows)*(340+50)
im=Image.new('RGB',(W,H),(24,22,21)); d=ImageDraw.Draw(im)
d.text((24,18),'Vorher: HD wie heute (Profil Orange)          Nachher: Akzentleiste A (App-Farbe)',font=ImageFont.truetype(FD+'IBMPlexSans-600.ttf',24),fill=(242,140,40))
y=60
for n,a,t in rows:
    d.text((24,y),t,font=f,fill=(230,222,210))
    im.paste(comp(n,ACC[a],False),(24,y+28)); im.paste(comp(n,ACC[a]),(24+664,y+28)); y+=340+50
im.save(sys.argv[1]); print(im.size)
