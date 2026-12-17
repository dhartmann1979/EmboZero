import sys, os, json, struct
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from multiprocessing import Pool
import scenes, tca
from PIL import Image
OUT=sys.argv[1] if len(sys.argv)>1 else os.environ.get('EMBO_OUT',os.path.join(os.path.dirname(os.path.abspath(__file__)),'out'))
# name, function, frames, fps, kwargs, kind(sd|internal|blocking), level range
SCENES=[
 ('L1_Embo_Signal_320x170','s_signal',24,8,{},'sd',(1,3)),
 ('L1_Embo_Sleep_320x170','s_sleep',24,6,{},'sd',(1,3)),
 ('L1_Embo_Hello_320x170','s_wave',20,8,{},'sd',(1,3)),
 ('L1_Embo_Snack_320x170','s_snack',24,6,{},'sd',(1,3)),
 ('L1_Embo_Trash_320x170','s_trash_frame',24,8,{},'sd',(1,3)),
 ('L1_Embo_Coding_320x170','s_laptop',24,6,{},'sd',(1,3)),
 ('L1_Embo_Reading_320x170','s_reading',24,6,{},'sd',(1,3)),
 ('L2_Embo_Music_320x170','s_music',24,8,{},'sd',(2,3)),
 ('L2_Embo_Nfc_320x170','s_nfc',24,8,{},'sd',(2,3)),
 ('L2_Embo_Infrared_320x170','s_tv',24,6,{},'sd',(2,3)),
 ('L2_Embo_Soldering_320x170','s_solder',24,8,{},'sd',(2,3)),
 ('L2_Embo_Wifi_320x170','s_wifi',24,8,{},'sd',(2,3)),
 ('L3_Embo_Satellite_320x170','s_stars',24,8,{},'sd',(3,3)),
 ('L3_Embo_Rain_320x170','s_rain',24,8,{},'sd',(3,3)),
 ('L1_Tv_128x47','s_tv',12,6,{'ir':False},'internal',(1,3)),
 ('L1_BadBattery_128x47','s_battery',12,4,{},'internal',(1,3)),
 ('L1_NoSd_128x49','s_nosd',12,6,{},'internal',(1,3)),
 ('L0_NoDb_128x51','s_nodb',8,6,{},'blocking',(0,0)),
 ('L0_SdBad_128x51','s_sd',8,6,{'ok':False},'blocking',(0,0)),
 ('L0_SdOk_128x51','s_sd',8,6,{},'blocking',(0,0)),
 ('L0_Url_128x51','s_url',8,4,{},'blocking',(0,0)),
 ('L0_NewMail_128x51','s_mail',8,6,{},'blocking',(0,0)),
]
def job(a):
    name,fn,n,k,kw=a
    f=getattr(scenes,fn)
    try: im=f(k,N=n,**kw)
    except TypeError: im=f(k,**kw)
    p=f'{OUT}/frames/{name}_{k:02d}.png'; im.save(p); return p
if __name__=='__main__':
    only=sys.argv[2:] 
    os.makedirs(OUT+'/frames',exist_ok=True)
    jobs=[(s[0],s[1],s[2],k,s[4]) for s in SCENES if (not only or s[0] in only) for k in range(s[2])]
    with Pool(4) as p:
        for _ in p.imap_unordered(job,jobs): pass
    print('rendered',len(jobs))
