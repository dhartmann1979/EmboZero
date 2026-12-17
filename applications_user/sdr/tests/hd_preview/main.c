#include "spectrum_hd.h"
#include "scanner.h"
#include <math.h>
#include <string.h>
extern uint16_t g_accent; void dump(const char*);
const Hop scan_hops[] = {{433920000,0,"","OOK",1},{868350000,0,"","OOK",2},{315000000,0,"","OOK",0},{433920000,0,"","FSK",1},{868350000,0,"","FSK",2},{915000000,0,"","OOK",3}};
const char* const scan_band_names[4] = {"315","433","868","915"};
uint8_t scan_confidence(const ScanEntry* e){ if(e->kind==KindUnknown) return 0; return e->count>=3?98:e->count==2?86:62;}
void spectrum_format_freq(char* out, size_t len, const SpecWindow* win, uint8_t x) {
    const uint64_t hz = (uint64_t)win->f_start_khz * 1000u + (uint64_t)win->f_step_hz * x + win->f_step_hz / 2;
    const uint32_t khz = (uint32_t)(hz / 1000u);
    snprintf(out, len, "%lu.%03lu", (unsigned long)(khz / 1000u), (unsigned long)(khz % 1000u));
}
static float spec(int x,int t){ float f=432.92f+2.0f*x/SPEC_W; float b=-100+ (rand()%40)/10.0f;
  struct{float fc,l,bw;int on;}s[]={{433.92f,-40,.012f,t%7<3},{434.42f,-64,.008f,1},{433.42f,-73,.02f,1},{433.1f,-82,.004f,1}};
  for(int i=0;i<4;i++) if(s[i].on){float d=(f-s[i].fc)/s[i].bw; float v=s[i].l-d*d*6; if(v>b)b=v;} return b; }
int main(){
  static SpecModel m; memset(&m,0,sizeof m);
  m.win.f_start_khz=432920; m.win.f_step_hz=2000000/SPEC_W; m.win.db_min=-110; m.win.db_max=-30; m.win.unit="dBm";
  strcpy(m.win.title,"CC1101 433.92 +-1"); strcpy(m.info,"1/12"); m.sweeps=40;
  for(int x=0;x<SPEC_W;x++) m.peak[x]=-200;
  for(int t=0;t<WF_ROWS;t++){ m.wf_head=(m.wf_head+1)%WF_ROWS; for(int x=0;x<SPEC_W;x++){float v=spec(x,t); m.level[x]=v; if(v>m.peak[x])m.peak[x]=v; float q=(v+97)/35; if(q<0)q=0; if(q>1)q=1; m.wf[m.wf_head][x]=q*255;} m.wf_count++; }
  for(int x=0;x<SPEC_W;x++) m.level[x]=spec(x,1);
  m.marker=128; g_accent=hdc_app_rgb(0xF28C28);
  const char* names[]={"live","peak","wf","split"};
  for(int i=0;i<4;i++){ m.mode=i; spectrum_draw_hd(&m,"CC1101","x"); char fn[32]; sprintf(fn,"spec_%s.ppm",names[i]); dump(fn);}
  static ScanModel s; memset(&s,0,sizeof s);
  struct {const char*n,*i;uint32_t hz;uint8_t hop,kind;int8_t r;uint16_t c;} E[]={
   {"Princeton","Key:0x5A3C91 Yek:0x893C5A",433920000,0,KindStatic,-42,7},
   {"KeeLoq 64bit","Key:0x2C4F8A1093E6B7D2",868350000,4,KindDynamic,-58,2},
   {"Nice FLO 12bit","Key:0x3F2",433920000,0,KindStatic,-66,3},
   {"Unbekannt","PWM 380/1140 us",434420000,0,KindUnknown,-62,4},
   {"Star Line 64bit","Key:0x91AB33F0C2D4E5F6",433920000,3,KindDynamic,-71,1}};
  for(int i=0;i<5;i++){ScanEntry*e=&s.e[i]; strcpy(e->name,E[i].n); strcpy(e->info,E[i].i); e->hz=E[i].hz; e->hop=E[i].hop; e->kind=E[i].kind; e->rssi=E[i].r; e->count=E[i].c; e->last=100000-(i*13+2)*1000;
    sprintf(e->detail,"%s\nKey:0x5A3C91\nYek:0x893C5A\nSn:0x05A3C9 Btn:1\nTe:390us",E[i].n);
    int bits[]={1,0,1,1,0,1,0,0,1,1,0,1,0,0,1,0,1,1,1,0}; e->pulse_n=40; e->pulse_level=1; for(int k=0;k<20;k++){e->pulses[2*k]=bits[k]?1140:380; e->pulses[2*k+1]=bits[k]?380:1140;} }
  s.n=5; s.sel=0; s.hop=0; s.fixed=-1; s.rssi=-45;
  scanner_draw(NULL,&s); dump("scan_list.ppm");
  s.detail=1; scanner_draw(NULL,&s); dump("scan_detail.ppm");
  s.sel=3; scanner_draw(NULL,&s); dump("scan_unknown.ppm");
  s.detail=0; s.n=0; scanner_draw(NULL,&s); dump("scan_empty.ppm");
  return 0; }
