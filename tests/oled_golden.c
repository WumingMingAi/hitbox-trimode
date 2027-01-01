/* SPDX-License-Identifier: MIT */
/* Golden-vector generator: serializes oled_frame() scenes to JSON on stdout.
   tests/oled_parity.mjs renders the same scenes with web-configurator/oled.mjs
   and must match byte-exactly, so the web preview is CI-proven to be the same
   pixels the firmware sends to the panel. */
#include "display.h"
#include <stdio.h>
#include <string.h>

static uint8_t frame[1024], canvas[1024];
static bool first = true;

static void scene(const char *name, const struct indicators *v, const struct oled_cfg *o,
                  const uint8_t key_pos[18][2], const uint8_t key_r[18],
                  const struct oled_pos *opos)
{
    oled_frame(frame, v, o, canvas, key_pos, key_r, opos);
    printf("%s{\"name\":\"%s\",\"view\":{\"keys\":%u,\"mv\":%u,\"active\":%u,"
           "\"player\":%u,\"socd\":%u,\"direction\":%u,\"macros\":%u,\"transport\":%u,"
           "\"wired\":%s,\"turbo\":%s,\"locked\":%s},\"oled\":{\"layout\":%u,"
           "\"flags\":%u,\"height\":%u},\"pos\":[",
           first ? "" : ",", name, v->keys, v->mv, v->active, v->player, v->socd,
           v->direction, v->macros, v->transport,
           v->wired ? "true" : "false", v->turbo ? "true" : "false",
           v->locked ? "true" : "false", o->layout, o->flags, o->height);
    first = false;
    for (unsigned i = 0; i < 18; ++i) printf("%s[%u,%u]", i ? "," : "", key_pos[i][0], key_pos[i][1]);
    printf("],\"r\":[");
    for (unsigned i = 0; i < 18; ++i) printf("%s%u", i ? "," : "", key_r[i]);
    printf("],\"opos\":[%u,%u,%u,%u,%u,%u,%u,%u,%u,%u],\"canvas\":\"",
           opos->mode_x, opos->socd_x, opos->dir_x, opos->prof_x, opos->player_x,
           opos->lock_x, opos->macro_x, opos->macro_y, opos->bar_x, opos->bar_y);
    for (unsigned i = 0; i < 1024; ++i) printf("%02x", canvas[i]);
    printf("\",\"frame\":\"");
    for (unsigned i = 0; i < 1024; ++i) printf("%02x", frame[i]);
    printf("\"}");
}

int main(void)
{
    static const struct oled_cfg classic = {0};
    static const uint8_t defpos[18][2] = {
        {2,39},
        {11,33},{20,33},{29,33},{20,45},
        {46,33},{67,33},{88,33},{109,33},{46,45},{67,45},{88,45},{109,45},
        {58,55},{72,55},{86,55},{100,55},{114,55}
    };
    static const uint8_t moved[18][2] = {
        {6,30},{15,20},{25,20},{35,20},{25,40},{50,20},{60,22},{70,24},{80,26},
        {50,30},{60,32},{70,34},{80,36},{20,45},{35,45},{50,45},{65,45},{80,45}
    };
    static const uint8_t defr[18] = {3,3,3,3,3,3,3,3,3,3,3,3,3,2,2,2,2,2};
    static const struct oled_pos defopos = {.mode_x=0,.socd_x=16,.dir_x=44,.prof_x=52,
        .player_x=64,.lock_x=76,.macro_x=0,.macro_y=9,.bar_x=0,.bar_y=20};
    memset(canvas, 0, sizeof(canvas));
    printf("[");
    struct indicators v = {0};
    scene("idle", &v, &classic, defpos, defr, &defopos);
    v = (struct indicators){.keys = (1u<<0)|(1u<<5)|(1u<<17)};
    scene("keys", &v, &classic, defpos, defr, &defopos);
    v = (struct indicators){.keys = 1u<<3};
    scene("flag-keys", &v, &(struct oled_cfg){.flags = OLED_FLAG_KEYS}, defpos, defr, &defopos);
    v = (struct indicators){.mv = 4200};
    scene("flag-bar", &v, &(struct oled_cfg){.flags = OLED_FLAG_BAR}, defpos, defr, &defopos);
    v = (struct indicators){.wired = true};
    scene("flag-mode", &v, &(struct oled_cfg){.flags = OLED_FLAG_MODE}, defpos, defr, &defopos);
    v = (struct indicators){.socd = 3};
    scene("flag-socd", &v, &(struct oled_cfg){.flags = OLED_FLAG_SOCD}, defpos, defr, &defopos);
    v = (struct indicators){.macros = 0x2a};
    scene("flag-macro", &v, &(struct oled_cfg){.flags = OLED_FLAG_MACRO}, defpos, defr, &defopos);
    v = (struct indicators){.keys = 1u<<11, .mv = 3900};
    scene("layout1", &v, &(struct oled_cfg){.layout = 1}, defpos, defr, &defopos);
    v = (struct indicators){.keys = (1u<<2)|(1u<<9), .mv = 3500};
    scene("layout1-h32", &v, &(struct oled_cfg){.layout = 1, .height = OLED_H32}, defpos, defr, &defopos);
    v = (struct indicators){.wired = true, .player = 3, .mv = 4100, .locked = true};
    scene("layout2", &v, &(struct oled_cfg){.layout = 2}, defpos, defr, &defopos);
    v = (struct indicators){.transport = TRANSPORT_BLE, .turbo = true, .macros = 0x15};
    scene("layout2-h32", &v, &(struct oled_cfg){.layout = 2, .height = OLED_H32}, defpos, defr, &defopos);
    for (unsigned i = 0; i < 1024; ++i) canvas[i] = (uint8_t)(i * 31);
    scene("layout3", &(struct indicators){0}, &(struct oled_cfg){.layout = 3}, defpos, defr, &defopos);
    for (unsigned i = 0; i < 1024; ++i) canvas[i] = (i / 128) % 2 ? 0xaa : 0x55;
    scene("layout3-h32", &(struct indicators){0}, &(struct oled_cfg){.layout = 3, .height = OLED_H32}, defpos, defr, &defopos);
    memset(canvas, 0, sizeof(canvas));
    v = (struct indicators){.keys = (1u<<2)|(1u<<9), .socd = 2, .direction = 1,
        .player = 4, .transport = TRANSPORT_ESB};
    scene("classic-h32", &v, &(struct oled_cfg){.height = OLED_H32}, defpos, defr, &defopos);
    v = (struct indicators){.keys = 0x3ffff, .mv = 4200, .active = 2, .player = 2,
        .socd = 1, .direction = 2, .macros = 0x3f, .transport = TRANSPORT_BLE, .turbo = true};
    scene("classic-full", &v, &classic, defpos, defr, &defopos);
    v = (struct indicators){.keys = (1u<<7)|(1u<<13)};
    scene("moved-pos", &v, &classic, moved, defr, &defopos);
    printf("]\n");
    return 0;
}
