/* SPDX-License-Identifier: MIT */
#include "display.h"
#include <string.h>
unsigned player_number(bool online,int lamp,unsigned slot)
{
    if (!online || lamp==0) return 0;
    if (lamp>=2 && lamp<=5) return lamp-1;
    if (lamp>=6 && lamp<=9) return lamp-5;
    return slot;
}
static void wheel(unsigned phase,uint8_t color[3])
{
    unsigned sector=phase/85;
    unsigned f=(phase%85)*3;
    color[sector]=255-f;
    color[(sector+1)%3]=f;
    color[(sector+2)%3]=0;
}
void lights_plan(const struct settings *s,const struct indicators *v,uint32_t now,
                 uint32_t idle_ms,bool sleep,struct lighting *out)
{
    memset(out,0,sizeof(*out));
    if (sleep) return;
    out->oled=(s->accessory==SSD1306 || s->accessory==SH1106) && idle_ms<s->idle_sec*1000u;
    if (s->accessory==BINARY_LED) out->binary=s->led_map[v->player];
    unsigned sum=0;
    for (unsigned i=0;i<s->count && s->rgb_mode!=RGB_OFF;i++) {
        if (s->rgb_mode==RGB_KEYS && !(v->keys & (1u<<i))) continue;
        uint8_t color[3]; memcpy(color,s->color,3);
        unsigned level=s->brightness;
        if (s->rgb_mode==RGB_RAINBOW) wheel(((now/12)%255+i*255/s->count)%255,color);
        if (s->rgb_mode==RGB_BREATHE) {
            unsigned phase=now%2000;
            level=level*(phase<1000 ? phase : 2000-phase)/1000;
        }
        for (unsigned c=0;c<3;c++) {
            out->rgb[i][c]=(unsigned)color[c]*level/255;
            sum+=out->rgb[i][c];
        }
    }
    /* 1 mA idle per installed pixel + 20 mA per full-scale colour channel. */
    unsigned budget=(RGB_BUDGET_MA-s->count)*255/20;
    for (unsigned i=0;i<s->count;i++) for (unsigned c=0;c<3;c++) {
        if (sum>budget) out->rgb[i][c]=(unsigned)out->rgb[i][c]*budget/sum;
        if (out->rgb[i][c]) out->rgb_lit=true;
    }
    out->powered=out->oled || out->binary || out->rgb_lit;
}
static void pixel(uint8_t *f,unsigned x,unsigned y) { f[(y/8)*128+x] |= 1u<<(y%8); }
/* Uppercase 3x5 glyphs, row major, MSB first. */
static const uint16_t digits[]={0x7b6f,0x2c97,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,0x7bef,0x7bcf};
static const uint16_t letters[]={
    0x2bed,0x6bae,0x3923,0x6b6e,0x79a7,0x79a4,0x396b,0x5bed,0x7497,0x124e,
    0x5bad,0x4927,0x5fed,0x5f6d,0x2b6a,0x6ba4,0x2b7b,0x6bad,0x39ce,0x7492,
    0x5b6f,0x5b6a,0x5bfd,0x5aad,0x5a92,0x72a7};
static void label(uint8_t *f,unsigned x,unsigned y,const char *str)
{
    while (*str) {
        char c=*str++;
        uint16_t g=c>='A' && c<='Z' ? letters[c-'A'] :
                   c>='0' && c<='9' ? digits[c-'0'] : c=='-' ? 0x1c0 : 0;
        for (unsigned n=0;n<15;n++) if (g & (1u<<(14-n))) pixel(f,x+n%3,y+n/3);
        x+=4;
    }
}
/* The classic 18-key map, pixel-identical to the v1.3 screen. */
static const uint8_t xy[18][2]={{3,26},{15,23},{27,26},{35,39},{55,21},{71,17},{87,18},{103,21},
    {55,35},{71,31},{87,32},{103,35},{17,6},{32,6},{47,6},{62,6},{77,6},{92,6}};
/* Compact 12-key hitbox map for 32-row panels: direction cross (U, D, L, R)
   plus the eight action keys; the six top-row keys are omitted. Shifted
   below the top battery bar of the minimal layout. */
static const uint8_t key32[12]={3,1,0,2,4,5,6,7,8,9,10,11};
static const uint8_t xy32b[12][2]={{11,9},{11,21},{2,21},{20,21},
    {44,9},{66,9},{88,9},{110,9},{44,21},{66,21},{88,21},{110,21}};
/* Midpoint circle: outline when idle, filled disk when pressed. */
static void circle(uint8_t *f,int cx,int cy,unsigned r,bool fill)
{
    int x=(int)r, y=0, err=1-(int)r;
    while (x>=y) {
        if (fill) {
            for (int i=-x;i<=x;i++) { pixel(f,(unsigned)(cx+i),(unsigned)(cy+y)); pixel(f,(unsigned)(cx+i),(unsigned)(cy-y)); }
            for (int i=-y;i<=y;i++) { pixel(f,(unsigned)(cx+i),(unsigned)(cy+x)); pixel(f,(unsigned)(cx+i),(unsigned)(cy-x)); }
        } else {
            pixel(f,(unsigned)(cx+x),(unsigned)(cy+y)); pixel(f,(unsigned)(cx+y),(unsigned)(cy+x));
            pixel(f,(unsigned)(cx-y),(unsigned)(cy+x)); pixel(f,(unsigned)(cx-x),(unsigned)(cy+y));
            pixel(f,(unsigned)(cx-x),(unsigned)(cy-y)); pixel(f,(unsigned)(cx-y),(unsigned)(cy-x));
            pixel(f,(unsigned)(cx+y),(unsigned)(cy-x)); pixel(f,(unsigned)(cx+x),(unsigned)(cy-y));
        }
        y++;
        if (err<0) err+=2*y+1;
        else { x--; err+=2*(y-x)+1; }
    }
}
static void draw_keys(uint8_t *f,const struct indicators *v,
                      const uint8_t map[][2],const uint8_t *keys,unsigned count,
                      const uint8_t key_r[18])
{
    /* Each 9x7 cell hosts a disc centered at +4/+3 with the per-key radius. */
    for (unsigned i=0;i<count;i++)
        circle(f,(int)map[i][0]+4,(int)map[i][1]+3,key_r[keys[i]],
               (v->keys & (1u<<keys[i]))!=0);
}
static const uint8_t self[18]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17};
static void keys18(uint8_t *f,const struct indicators *v,const uint8_t key_r[18])
{
    draw_keys(f,v,xy,self,18,key_r);
}
/* Single-row 18-key strip for 32-row panels: per-key discs, pressed = filled. */
static void draw_strip(uint8_t *f,const struct indicators *v,const uint8_t key_r[18])
{
    for (unsigned i=0;i<18;i++)
        circle(f,(int)(i*7)+3,28,key_r[i],(v->keys & (1u<<i))!=0);
}
/* 8x8 transport icons, row major, MSB left. */
static const uint8_t icon_usb[8]={0x24,0x24,0xff,0x6c,0x6c,0xff,0x42,0x42};
static const uint8_t icon_bt[8]={0x08,0x1c,0x14,0x7f,0x14,0x1c,0x08,0x00};
static const uint8_t icon_2g[8]={0x10,0x18,0x14,0xc9,0x14,0x18,0x10,0x00};
static void icon(uint8_t *f,unsigned x,unsigned y,const uint8_t rows[8])
{
    for (unsigned r=0;r<8;r++) for (unsigned c=0;c<8;c++)
        if (rows[r] & (1u<<(7-c))) pixel(f,x+c,y+r);
}
static void mode_icon(uint8_t *f,unsigned x,unsigned y,const struct indicators *v)
{
    icon(f,x,y,v->wired ? icon_usb : v->transport==TRANSPORT_BLE ? icon_bt : icon_2g);
}
/* Battery bar: 24x9 outline with a 2x4 nub, 22-pixel fill and a 3-digit
   percentage at x+30. Same pct formula as the classic text row. */
static void bar(uint8_t *f,unsigned x,unsigned y,uint16_t mv)
{
    for (unsigned i=0;i<24;i++) { pixel(f,x+i,y); pixel(f,x+i,y+8); }
    for (unsigned i=0;i<9;i++) { pixel(f,x,y+i); pixel(f,x+23,y+i); }
    for (unsigned i=0;i<4;i++) { pixel(f,x+24,y+2+i); pixel(f,x+25,y+2+i); }
    if (mv) {
        unsigned pct=mv>=4200 ? 100 : mv<=3300 ? 0 : (mv-3300)/9;
        unsigned fill=pct*22/100;
        for (unsigned i=0;i<fill;i++) for (unsigned j=1;j<8;j++) pixel(f,x+1+i,y+j);
        char val[]={pct==100?'1':' ',pct>=10?(char)('0'+pct/10%10):' ',(char)('0'+pct%10),0};
        label(f,x+30,y+2,val);
    } else label(f,x+30,y+2,"--");
}
void oled_frame(uint8_t f[1024],const struct indicators *v,const struct oled_cfg *o,
                const uint8_t canvas[1024],const uint8_t key_pos[18][2],
                const uint8_t key_r[18],const struct oled_pos *opos)
{
    static const char *const socd[]={"NEUTRAL","UP","LAST","FIRST"};
    static const char *const dir[]={"DPAD","LS","RS"};
    memset(f,0,1024);
    for (unsigned i=0;i<1024;i++) f[i]|=canvas[i];
    if (o->layout==3) return; /* pure custom art: elements and flags ignored */
    bool h32=o->height==OLED_H32;
    if (o->layout==1) {
        /* Minimal: key map plus the battery bar. */
        if (!(o->flags & OLED_FLAG_KEYS)) {
            if (h32) draw_keys(f,v,xy32b,key32,12,key_r);
            else keys18(f,v,key_r);
        }
        if (!(o->flags & OLED_FLAG_BAR)) bar(f,h32?2:0,h32?0:49,v->mv);
        return;
    }
    if (o->layout==2) {
        /* Status: transport icon, player, battery bar and the text lines. */
        unsigned y0=h32?1:4;
        if (!(o->flags & OLED_FLAG_MODE)) mode_icon(f,8,y0,v);
        char player[]={'P',v->player ? (char)('0'+v->player) : '-',0};
        label(f,20,y0+1,player);
        if (!(o->flags & OLED_FLAG_BAR)) bar(f,40,y0,v->mv);
        if (v->locked) label(f,20,h32?11:14,"LOCK");
        else if (v->turbo) label(f,20,h32?11:14,"TURBO");
        if (!(o->flags & OLED_FLAG_SOCD)) {
            label(f,8,h32?20:24,socd[v->socd]);
            label(f,44,h32?20:24,dir[v->direction]);
        }
        if (!(o->flags & OLED_FLAG_MACRO) && v->macros) {
            label(f,8,h32?26:34,"MACRO");
            for (unsigned i=0;i<MACRO_COUNT;i++) if (v->macros & (1u<<i)) {
                char n[]={(char)('1'+i),0}; label(f,60+5*i,h32?26:34,n);
            }
        }
        return;
    }
    /* Default layout: status bar of compact tokens, a macro row, the battery
       bar and the hitbox-shaped key grid (a 7x7 key strip at 32 rows). The
       64-row element positions come from opos (dragged in the web editor). */
    if (!(o->flags & OLED_FLAG_MODE))
        label(f,opos->mode_x,0,v->wired ? "USB" : v->transport==TRANSPORT_BLE ? "BT" : "2G");
    if (!(o->flags & OLED_FLAG_SOCD)) {
        char token[]={'S','O','C','D','-',"NULF"[v->socd],0};
        label(f,opos->socd_x,0,token);
    }
    char d[]={"DLR"[v->direction],0};
    label(f,opos->dir_x,0,d);
    char prof[]={(char)('0'+(v->active+1)/10),(char)('0'+(v->active+1)%10),0};
    label(f,opos->prof_x,0,prof);
    char player[]={'P',v->player ? (char)('0'+v->player) : '-',0};
    label(f,opos->player_x,0,player);
    if (v->locked) label(f,opos->lock_x,0,"LOCK");
    else if (v->turbo) label(f,opos->lock_x,0,"TURBO");
    if (h32) {
        if (!(o->flags & OLED_FLAG_BAR)) bar(f,0,9,v->mv);
        if (!(o->flags & OLED_FLAG_MACRO) && v->macros) {
            label(f,52,9,"MACRO");
            for (unsigned i=0;i<MACRO_COUNT;i++) if (v->macros & (1u<<i)) {
                char n[]={(char)('1'+i),0}; label(f,76+5*i,9,n);
            }
        }
        if (!(o->flags & OLED_FLAG_KEYS)) draw_strip(f,v,key_r);
        return;
    }
    if (!(o->flags & OLED_FLAG_MACRO) && v->macros) {
        label(f,opos->macro_x,opos->macro_y,"MACRO");
        for (unsigned i=0;i<MACRO_COUNT;i++) if (v->macros & (1u<<i)) {
            char n[]={(char)('1'+i),0}; label(f,opos->macro_x+36+5*i,opos->macro_y,n);
        }
    }
    if (!(o->flags & OLED_FLAG_BAR)) bar(f,opos->bar_x,opos->bar_y,v->mv);
    if (!(o->flags & OLED_FLAG_KEYS)) draw_keys(f,v,key_pos,self,18,key_r);
}
