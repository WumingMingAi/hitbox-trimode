/* SPDX-License-Identifier: MIT */
#pragma once
#include "protocol.h"
#include "effects.h"
enum { KEY_COUNT=18, PROFILE_COUNT=4, ACTION_COUNT=27 };
enum action {
    UP, DOWN, LEFT, RIGHT, START, BACK, LS_CLICK, RS_CLICK, LB, RB,
    GUIDE, AUX, A, B, X, Y, LT, RT, UNBOUND, NEXT_PROFILE, TURBO_KEY, MACRO_1
};
enum { SOCD_NEUTRAL, SOCD_UP, SOCD_LAST, SOCD_FIRST };
enum { HAT, LEFT_STICK, RIGHT_STICK };
/* TRANSPORT_USB is the wired runtime state; the persisted configuration
   stores the wireless preference only (ESB or BLE). */
enum transport { TRANSPORT_USB = 0, TRANSPORT_ESB = 1, TRANSPORT_BLE = 2 };
/* OLED custom art: layout preset, element visibility and panel height.
   flags uses inverted semantics (bit set = hide) so a zero value from an
   older web page keeps every element visible, matching the v1.3 screen. */
enum { OLED_LAYOUT_MAX = 3, OLED_FLAG_BAR = 1, OLED_FLAG_MODE = 2, OLED_FLAG_KEYS = 4,
       OLED_FLAG_SOCD = 8, OLED_FLAG_MACRO = 16, OLED_FLAGS_MAX = 31, OLED_H32 = 1,
       OLED_CANVAS_BYTES = 1024 };
struct oled_cfg { uint8_t layout, flags, height; };
/* Draggable element positions for the default layout (64-row view). The
   header tokens share row 0 and carry only their x; macro and bar carry
   both axes. */
struct oled_pos { uint8_t mode_x, socd_x, dir_x, prof_x, player_x, lock_x, macro_x, macro_y, bar_x, bar_y; };
struct profile { uint8_t socd, output, debounce, map[KEY_COUNT]; };
/* transport is the last field: appended in NVS schema v4 without moving anything.
   oled and canvas follow in v5, key_pos in v6, key_r in v7, opos in v8; all are
   pure trailing appends so prefix reads migrate old records byte-exactly
   (settings inside fx never moved). key_r is the per-key disc radius (1-3 px). */
struct configuration { uint8_t version, active, divider_x10; struct profile profiles[PROFILE_COUNT]; struct effects fx; uint8_t eager, locked, neutral, transport; struct oled_cfg oled; uint8_t canvas[OLED_CANVAS_BYTES]; uint8_t key_pos[18][2]; uint8_t key_r[18]; struct oled_pos opos; };
struct engine {
    uint32_t raw, stable, changed_ms[KEY_COUNT], logical;
    int8_t priority[2]; /* First direction held on each opposing pair. Zero means a tie. */
    bool profile_edge, eager, neutral;
};
void config_defaults(struct configuration *c);
bool profile_valid(const struct profile *p);
bool config_valid(const struct configuration *c);
void engine_keys(struct engine *e,const struct profile *p,uint32_t raw,uint32_t ms);
struct gp_input engine_output(struct engine *e,const struct profile *p,uint32_t logical);
struct gp_input engine_scan(struct engine *e, const struct profile *p, uint32_t raw, uint32_t ms);
