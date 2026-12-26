#include "controls.h"
#include "rail.h"
#include <assert.h>
#define K(i) (1u<<(i))
static unsigned pins[4],n;
static void high_z(uint32_t pin) { assert(n<3);pins[n++]=pin; }
static void disable(uint32_t pin) { assert(n==3);pins[n++]=pin; }
int main(void)
{
    struct configuration c;config_defaults(&c);struct engine e={.eager=true};struct playback fx={0};
    struct profile *p=&c.profiles[0];p->debounce=5;
    engine_keys(&e,p,K(8),0);assert(e.stable==K(8));
    engine_keys(&e,p,0,1);engine_keys(&e,p,K(8),2);engine_keys(&e,p,0,3);
    engine_keys(&e,p,0,7);assert(e.stable);engine_keys(&e,p,0,8);assert(!e.stable);
    struct chord g={0};uint32_t keys=K(AUX)|K(START)|K(BACK);
    chord_tick(&g,keys,0,true);assert(!chord_tick(&g,0,1999,true));
    chord_tick(&g,keys,3000,true);chord_tick(&g,keys,5000,true);
    assert(!chord_tick(&g,K(AUX),5001,true));assert(chord_tick(&g,0,5002,true)==TOGGLE_LOCK);
    uint32_t mode=K(AUX)|K(START);
    chord_tick(&g,mode,0,true);assert(!chord_tick(&g,0,1999,true));
    chord_tick(&g,mode,3000,true);assert(!chord_tick(&g,0,3001,true));
    chord_tick(&g,mode,4000,true);chord_tick(&g,mode,6000,true);
    assert(!chord_tick(&g,K(AUX),6001,true));assert(chord_tick(&g,0,6002,true)==SWITCH_MODE);
    /* ENTER_CFG needs LS held with AUX+START; adding it mid-chord retimes the
       new chord so SWITCH_MODE never fires. */
    uint32_t cfg=K(AUX)|K(START)|K(LS_CLICK);
    chord_tick(&g,mode,0,true);
    chord_tick(&g,mode,1500,true);
    chord_tick(&g,cfg,2000,true);
    chord_tick(&g,cfg,3999,true);
    chord_tick(&g,cfg,4100,true);
    assert(!chord_tick(&g,K(AUX),4200,true));
    assert(chord_tick(&g,0,4300,true)==ENTER_CFG);
    /* OPEN_PAIR still fires on its own chord. */
    uint32_t pair=K(AUX)|K(LS_CLICK)|K(RS_CLICK);
    chord_tick(&g,pair,0,true);
    chord_tick(&g,pair,2100,true);
    assert(chord_tick(&g,0,2101,true)==OPEN_PAIR);
    c.locked=c.neutral=1;p->socd=SOCD_UP;c.fx.settings.allow[1]=1u<<(A-8);
    fx.playing=63;e.logical=MENU_BITS|K(UP)|K(DOWN)|K(A)|K(MACRO_1);
    assert(gameplay(&e,p,&fx,&c,false,10).buttons==K(A) && !fx.playing && !fx.pulsing);
    assert(gameplay(&e,p,&fx,&c,false,55).buttons==K(A));
    isolate_rail(high_z,disable);
    assert(n==4 && pins[0]==33 && pins[1]==34 && pins[2]==39 && pins[3]==13);
    struct rail rail={0};uint32_t t=UINT32_MAX-4;
    assert(rail_step(&rail,true,t)==RAIL_ENABLE && rail_step(&rail,true,t+12)==RAIL_WAIT);
    assert(rail_step(&rail,true,t+13)==RAIL_DRIVE && rail_step(&rail,false,t+13)==RAIL_ISOLATE_OFF);
    assert(rail_step(&rail,true,t+14)==RAIL_ENABLE && rail_step(&rail,false,t+15)==RAIL_ISOLATE_OFF);
}
