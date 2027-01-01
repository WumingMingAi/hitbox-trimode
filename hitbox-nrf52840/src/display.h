/* SPDX-License-Identifier: MIT */
#pragma once
#include "engine.h"
struct indicators {
    uint64_t lamp_session;
    uint32_t keys;
    uint16_t mv, lamp_gen;
    uint8_t active, player, socd, direction, macros, transport;
    bool wired, turbo, locked;
};
struct lighting {
    uint8_t rgb[RGB_COUNT][3], binary;
    bool oled, powered, rgb_lit;
};
unsigned player_number(bool online,int lamp,unsigned slot);
void lights_plan(const struct settings *s,const struct indicators *v,uint32_t now,
                 uint32_t idle_ms,bool sleep,struct lighting *out);
/* Renders the OLED framebuffer: the user's custom art first, then the live
   elements per the layout preset, visibility flags, panel height, the per-key
   grid (18 x {x,y} positions plus 1-3 px disc radii) and the draggable
   element positions (default layout, 64 rows). */
void oled_frame(uint8_t frame[1024],const struct indicators *v,const struct oled_cfg *o,
                const uint8_t canvas[1024],const uint8_t key_pos[18][2],
                const uint8_t key_r[18],const struct oled_pos *opos);
