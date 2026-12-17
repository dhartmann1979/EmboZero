#include <stdio.h>
#include <hdc_app.h>
#include <nui.h>
#include <string.h>
#include <hdc_statusbar.h>
static uint16_t fb[320*170];
extern const NuiFont hdc_app_font_tiny, hdc_app_font_mono;
static const NuiFont* F(HdcAppFont f){switch(f){case HdcAppFontTiny:return &hdc_app_font_tiny;case HdcAppFontMono:return &hdc_app_font_mono;case HdcAppFontBody:return &nui_font_body;case HdcAppFontTitle:return &nui_font_title;default:return &nui_font_small;}}
static NuiSurface* N(HdcAppSurface*s){static NuiSurface n;n.px=s->px;n.w=s->w;n.h=s->h;n.stride=s->stride;return &n;}
uint16_t g_accent;
bool hdc_app_surface_begin(HdcAppSurface* s){NuiTheme t;nui_theme_from_colors(&t,nui_rgb(20,17,15),g_accent);t.text=nui_rgb(243,237,228);t.text_dim=nui_mix(t.text,t.bg,110);
 /* like the firmware: the HD status bar takes the top rows */
 HdcStatusState st;memset(&st,0,sizeof st);st.time_valid=1;st.hour=21;st.minute=7;st.day=17;st.month=12;st.battery_valid=1;st.battery_pct=78;st.sd=1;st.accent=0xF28C28;strcpy(st.title,"SDR");
 hdc_statusbar_render(fb,320,&st);
 s->px=fb+HDC_STATUSBAR_H*320;s->w=320;s->h=170-HDC_STATUSBAR_H;s->stride=320;s->bg=t.bg;s->bg2=t.bg2;s->panel=t.panel;s->text=t.text;s->text_dim=t.text_dim;s->accent=t.accent;s->on_accent=t.on_accent;return true;}
void hdc_app_surface_end(void){}
uint16_t hdc_app_rgb(uint32_t c){return nui_rgb(c>>16,c>>8,c);}
uint16_t hdc_app_mix(uint16_t a,uint16_t b,uint8_t x){return nui_mix(a,b,x);}
void hdc_app_fill(HdcAppSurface*s,int x,int y,int w,int h,uint16_t c){nui_fill_rect(N(s),x,y,w,h,c);}
void hdc_app_fill_round(HdcAppSurface*s,int x,int y,int w,int h,int r,uint16_t c){nui_fill_round_rect(N(s),x,y,w,h,r,c);}
void hdc_app_vgrad(HdcAppSurface*s,int x,int y,int w,int h,uint16_t a,uint16_t b){nui_fill_rect_vgrad(N(s),x,y,w,h,a,b);}
int hdc_app_text(HdcAppSurface*s,HdcAppFont f,int x,int y,const char*u,uint16_t c,int m){return nui_text(N(s),F(f),x,y,u,c,m);}
int hdc_app_text_width(HdcAppFont f,const char*u){return nui_text_width(F(f),u);}
int hdc_app_font_height(HdcAppFont f){return F(f)->line_height;}
int hdc_app_font_ascent(HdcAppFont f){return F(f)->ascent;}
void dump(const char* fn){FILE*f=fopen(fn,"wb");fprintf(f,"P6\n320 170\n255\n");for(int i=0;i<320*170;i++){uint16_t v=fb[i];v=(v<<8)|(v>>8);fputc((v>>11)<<3,f);fputc(((v>>5)&63)<<2,f);fputc((v&31)<<3,f);}fclose(f);}
