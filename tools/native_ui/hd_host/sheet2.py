import sys
sys.path.insert(0,'.')
from comp import *
from PIL import Image, ImageDraw, ImageFont
rows=[('s_dialog','Dialog (z. B. Löschen)'),('s_receiver','Sub-GHz: Empfangene Signale'),('s_scanning','Sub-GHz: Suche – Embo statt Delfin'),
      ('s_saved','Gespeichert – Embo statt Delfin'),('s_nfcread','NFC lesen – T-Embed statt Flipper'),('s_textinput','Bildschirmtastatur'),('s_byteinput','Hex-Eingabe')]
FB='../../../studio/assets/fonts/IBMPlexSans-600.ttf'
F=ImageFont.truetype(FB,26); F2=ImageFont.truetype(FB,20)
im=Image.new('RGB',(2*640+60,90+len(rows)*400),(24,24,28)); d=ImageDraw.Draw(im)
d.text((20,24),'Heute: 128×64 hochskaliert',font=F,fill=(190,190,190)); d.text((680,24),'Neu: HD, nativ 320×170',font=F,fill=(255,170,90))
for i,(n,label) in enumerate(rows):
    y=80+i*400
    d.text((20,y),label,font=F2,fill=(220,220,220))
    im.paste(render(classic(n)).resize((640,340),Image.LANCZOS),(20,y+34))
    im.paste(render(hd(n),n).resize((640,340),Image.LANCZOS),(680,y+34))
im.save(sys.argv[1])
