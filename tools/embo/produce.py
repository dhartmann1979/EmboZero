import sys, os, json, struct
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from multiprocessing import Pool
import scenes, tca
from PIL import Image
OUT=sys.argv[1] if len(sys.argv)>1 else os.environ.get('EMBO_OUT',os.path.join(os.path.dirname(os.path.abspath(__file__)),'out'))
# name, function, frames, fps, kwargs, kind(sd|internal|blocking), level range
SCENES=[
 ('L1_Embo_Signal_320x170','s_signal',48,8,{'stretch':24},'sd',(1,3)),
 ('L1_Embo_Sleep_320x170','s_sleep',48,8,{'stretch':24},'sd',(1,3)),
 ('L1_Embo_Hello_320x170','s_wave',40,8,{'stretch':20},'sd',(1,3)),
 ('L1_Embo_Snack_320x170','s_snack',48,8,{'stretch':24},'sd',(1,3)),
 ('L1_Embo_Trash_320x170','s_trash_frame',48,8,{'stretch':24},'sd',(1,3)),
 ('L1_Embo_Coding_320x170','s_laptop',48,8,{'stretch':24},'sd',(1,3)),
 ('L1_Embo_Reading_320x170','s_reading',48,8,{'stretch':24},'sd',(1,3)),
 ('L2_Embo_Music_320x170','s_music',48,8,{'stretch':24},'sd',(2,3)),
 ('L2_Embo_Nfc_320x170','s_nfc',48,8,{'stretch':24},'sd',(2,3)),
 ('L2_Embo_Infrared_320x170','s_tv',48,8,{'stretch':24},'sd',(2,3)),
 ('L2_Embo_Soldering_320x170','s_solder',48,8,{'stretch':24},'sd',(2,3)),
 ('L2_Embo_Wifi_320x170','s_wifi',48,8,{'stretch':24},'sd',(2,3)),
 ('L3_Embo_Satellite_320x170','s_stars',48,8,{'stretch':24},'sd',(3,3)),
 ('L3_Embo_Rain_320x170','s_rain',48,8,{'stretch':24},'sd',(3,3)),
 # time of day, seasons and occasions (scenes2.py; see sdcard/embo/schedule.txt).
 # 'stretch': drawn for 32 steps, rendered with 48 in-between frames (longer and smoother)
 ('L1_Embo_Morning_320x170','scenes2.s_morning',48,6,{'stretch':32},'sd',(1,3)),
 ('L1_Embo_Winter_320x170','scenes2.s_winter',48,6,{'stretch':32},'sd',(1,3)),
 ('L1_Embo_Summer_320x170','scenes2.s_summer',48,6,{'stretch':32},'sd',(1,3)),
 ('L1_Embo_Autumn_320x170','scenes2.s_autumn',48,6,{'stretch':32},'sd',(1,3)),
 ('L1_Embo_Advent1_320x170','scenes2.s_advent',48,6,{'stretch':32,'n':1},'sd',(1,3)),
 ('L1_Embo_Advent2_320x170','scenes2.s_advent',48,6,{'stretch':32,'n':2},'sd',(1,3)),
 ('L1_Embo_Advent3_320x170','scenes2.s_advent',48,6,{'stretch':32,'n':3},'sd',(1,3)),
 ('L1_Embo_Advent4_320x170','scenes2.s_advent',48,6,{'stretch':32,'n':4},'sd',(1,3)),
 ('L1_Embo_Christmas_320x170','scenes2.s_xmas',48,6,{'stretch':32},'sd',(1,3)),
 ('L1_Embo_NewYear_320x170','scenes2.s_newyear',48,6,{'stretch':32,'year':'2027'},'sd',(1,3)),
 ('L1_Embo_Halloween_320x170','scenes2.s_halloween',48,6,{'stretch':32},'sd',(1,3)),
 ('L1_Embo_Easter_320x170','scenes2.s_easter',48,6,{'stretch':32},'sd',(1,3)),
 ('L1_Embo_Birthday_320x170','scenes2.s_birthday',48,6,{'stretch':32},'sd',(1,3)),
 ('L1_Embo_Holiday_320x170','scenes2.s_holiday',48,6,{'stretch':32},'sd',(1,3)),
 # needs (applications/services/desktop/embo_pet.c)
 ('L1_Embo_Hungry_320x170','scenes2.s_hungry',48,6,{'stretch':32},'sd',(1,3)),
 ('L1_Embo_Tired_320x170','scenes2.s_tired',48,6,{'stretch':32},'sd',(1,3)),
 ('L1_Embo_Sulk_320x170','scenes2.s_sulk',48,6,{'stretch':32},'sd',(1,3)),
 ('L1_Tv_128x47','s_tv',12,6,{'ir':False},'internal',(1,3)),
 ('L1_BadBattery_128x47','s_battery',12,4,{},'internal',(1,3)),
 ('L1_NoSd_128x49','s_nosd',12,6,{},'internal',(1,3)),
 ('L0_NoDb_128x51','s_nodb',8,6,{},'blocking',(0,0)),
 ('L0_SdBad_128x51','s_sd',8,6,{'ok':False},'blocking',(0,0)),
 ('L0_SdOk_128x51','s_sd',8,6,{},'blocking',(0,0)),
 ('L0_Url_128x51','s_url',8,4,{},'blocking',(0,0)),
 ('L0_NewMail_128x51','s_mail',8,6,{},'blocking',(0,0)),
]
import scenes2
def job(a):
    name,fn,n,k,kw=a
    kw=dict(kw); base=kw.pop('stretch',None)
    # the life layer only for SD animations: the built-in ones live in flash,
    # where every changed pixel costs space
    life=kw.pop('_life',True)
    mod,_,fname=fn.rpartition('.')
    f=getattr(scenes2 if mod=='scenes2' else scenes,fname)
    scenes.set_life(k,n) if life else scenes.set_life_off()
    if base:
        im=f(k*base/n,N=base,**kw)
    else:
        try: im=f(k,N=n,**kw)
        except TypeError: im=f(k,**kw)
    p=f'{OUT}/frames/{name}_{k:02d}.png'; im.save(p); return p
if __name__=='__main__':
    only=sys.argv[2:] 
    os.makedirs(OUT+'/frames',exist_ok=True)
    jobs=[(s[0],s[1],s[2],k,dict(s[4],_life=s[5]=='sd')) for s in SCENES if (not only or s[0] in only) for k in range(s[2])]
    with Pool(4) as p:
        for _ in p.imap_unordered(job,jobs): pass
    print('rendered',len(jobs))
