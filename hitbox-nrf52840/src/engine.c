/* SPDX-License-Identifier: MIT */
#include "engine.h"
#define MASK(i) (1u << (i))
/* Default key grid, classic HitBox arrangement: LS sits left of the
   direction row (LEFT/DOWN/RIGHT), UP below centre (thumb position),
   then the 4x2 action cluster and the five small function keys across
   the top edge. */
static const uint8_t default_key_pos[18][2] = {
    {11,22},
    {24,19},{38,20},{51,23},{59,40},
    {79,21},{91,19},{104,18},{116,19},{79,34},{92,31},{104,31},{117,31},
    {72,6},{83,6},{94,6},{105,6},{116,6}
};
void config_defaults(struct configuration *c)
{
    static const uint8_t layout[KEY_COUNT] = {
        LS_CLICK, LEFT, DOWN, RIGHT, UP, X, Y, RB, LB, A, B, RT, LT,
        START, BACK, GUIDE, RS_CLICK, AUX
    };
    *c = (struct configuration){.version=8, .transport=TRANSPORT_ESB};
    effects_defaults(&c->fx);
    memcpy(c->key_pos, default_key_pos, sizeof(c->key_pos));
    for (unsigned i=0; i<KEY_COUNT; ++i) c->key_r[i] = i>=13 ? 2 : 3;
    c->opos = (struct oled_pos){.mode_x=3, .socd_x=18, .dir_x=44, .prof_x=52,
        .player_x=63, .lock_x=76, .macro_x=0, .macro_y=9, .bar_x=4, .bar_y=8};
    for (unsigned i=0; i<PROFILE_COUNT; ++i) {
        c->profiles[i].debounce = 2;
        memcpy(c->profiles[i].map, layout, sizeof(layout));
    }
}
bool profile_valid(const struct profile *p)
{
    if (p->socd > SOCD_FIRST || p->output > RIGHT_STICK ||
        !p->debounce || p->debounce > 10) return false;
    for (unsigned i=0; i<KEY_COUNT; ++i)
        if (p->map[i] >= ACTION_COUNT) return false;
    return true;
}
bool config_valid(const struct configuration *c)
{
    if (c->divider_x10 && (c->divider_x10 < 15 || c->divider_x10 > 50)) return false;
    if (!effects_valid(&c->fx) || c->version != 8 || c->eager>1 || c->locked>1 || c->neutral>1 ||
        (c->transport != TRANSPORT_ESB && c->transport != TRANSPORT_BLE) ||
        c->active >= PROFILE_COUNT || c->oled.layout > OLED_LAYOUT_MAX ||
        c->oled.flags > OLED_FLAGS_MAX || c->oled.height > OLED_H32) return false;
    for (unsigned i=0; i<KEY_COUNT; ++i)
        if (c->key_pos[i][0] > 127 || c->key_pos[i][1] > 63 || !c->key_r[i] || c->key_r[i] > 3) return false;
    if (c->opos.mode_x > 127 || c->opos.socd_x > 127 || c->opos.dir_x > 127 ||
        c->opos.prof_x > 127 || c->opos.player_x > 127 || c->opos.lock_x > 127 ||
        c->opos.macro_x > 127 || c->opos.macro_y > 58 || c->opos.bar_x > 127 ||
        c->opos.bar_y > 55) return false;
    for (unsigned i=0; i<PROFILE_COUNT; ++i)
        if (!profile_valid(&c->profiles[i])) return false;
    return true;
}
static int resolve(uint32_t keys, unsigned negative, unsigned positive,
                   int8_t *first, uint8_t socd, bool vertical)
{
    bool n = keys & MASK(negative), p = keys & MASK(positive);
    if (!n || !p) {
        *first = (int)p - (int)n;
        return *first;
    }
    if (socd == SOCD_UP && vertical) return 1;
    if (socd == SOCD_FIRST) return *first;
    if (socd == SOCD_LAST) return -*first;
    return 0;
}
void engine_keys(struct engine *e, const struct profile *p, uint32_t raw, uint32_t ms)
{
    uint32_t logical=0;
    for (unsigned i=0; i<KEY_COUNT; ++i) {
        uint32_t b = MASK(i);
        if ((raw ^ e->raw) & b) e->changed_ms[i] = ms;
        if ((e->eager && (raw & b)) || ms - e->changed_ms[i] >= p->debounce)
            e->stable = (e->stable & ~b) | (raw & b);
        if (e->stable & b) logical |= MASK(p->map[i]);
    }
    e->raw = raw;
    e->profile_edge = (logical & ~e->logical & MASK(NEXT_PROFILE)) != 0;
    e->logical = logical;
}
struct gp_input engine_output(struct engine *e,const struct profile *p,uint32_t logical)
{
    int x = resolve(logical, LEFT, RIGHT, &e->priority[0], e->neutral ? SOCD_NEUTRAL : p->socd, false);
    int y = resolve(logical, DOWN, UP, &e->priority[1], e->neutral ? SOCD_NEUTRAL : p->socd, true);
    struct gp_input out = {.buttons = logical & 0xfff0,
        .lt = (logical & MASK(LT)) ? 255 : 0, .rt = (logical & MASK(RT)) ? 255 : 0};
    if (p->output == HAT)
        out.buttons |= (y>0) | ((y<0)<<1) | ((x<0)<<2) | ((x>0)<<3);
    else {
        int16_t sx = x < 0 ? INT16_MIN : x * INT16_MAX;
        int16_t sy = y < 0 ? INT16_MIN : y * INT16_MAX;
        if (p->output == LEFT_STICK) { out.lx=sx; out.ly=sy; }
        else { out.rx=sx; out.ry=sy; }
    }
    return out;
}

struct gp_input engine_scan(struct engine *e,const struct profile *p,uint32_t raw,uint32_t ms)
{
    engine_keys(e,p,raw,ms);
    return engine_output(e,p,e->logical);
}
