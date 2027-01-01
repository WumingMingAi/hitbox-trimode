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

static void scene(const char *name, const struct indicators *v, const struct oled_cfg *o)
{
    oled_frame(frame, v, o, canvas);
    printf("%s{\"name\":\"%s\",\"view\":{\"keys\":%u,\"mv\":%u,\"active\":%u,"
           "\"player\":%u,\"socd\":%u,\"direction\":%u,\"macros\":%u,\"transport\":%u,"
           "\"wired\":%s,\"turbo\":%s,\"locked\":%s},\"oled\":{\"layout\":%u,"
           "\"flags\":%u,\"height\":%u},\"canvas\":\"",
           first ? "" : ",", name, v->keys, v->mv, v->active, v->player, v->socd,
           v->direction, v->macros, v->transport,
           v->wired ? "true" : "false", v->turbo ? "true" : "false",
           v->locked ? "true" : "false", o->layout, o->flags, o->height);
    first = false;
    for (unsigned i = 0; i < 1024; ++i) printf("%02x", canvas[i]);
    printf("\",\"frame\":\"");
    for (unsigned i = 0; i < 1024; ++i) printf("%02x", frame[i]);
    printf("\"}");
}

int main(void)
{
    static const struct oled_cfg classic = {0};
    memset(canvas, 0, sizeof(canvas));
    printf("[");
    struct indicators v = {0};
    scene("idle", &v, &classic);
    v = (struct indicators){.keys = (1u<<0)|(1u<<5)|(1u<<17)};
    scene("keys", &v, &classic);
    v = (struct indicators){.keys = 1u<<3};
    scene("flag-keys", &v, &(struct oled_cfg){.flags = OLED_FLAG_KEYS});
    v = (struct indicators){.mv = 4200};
    scene("flag-bar", &v, &(struct oled_cfg){.flags = OLED_FLAG_BAR});
    v = (struct indicators){.wired = true};
    scene("flag-mode", &v, &(struct oled_cfg){.flags = OLED_FLAG_MODE});
    v = (struct indicators){.socd = 3};
    scene("flag-socd", &v, &(struct oled_cfg){.flags = OLED_FLAG_SOCD});
    v = (struct indicators){.macros = 0x2a};
    scene("flag-macro", &v, &(struct oled_cfg){.flags = OLED_FLAG_MACRO});
    v = (struct indicators){.keys = 1u<<11, .mv = 3900};
    scene("layout1", &v, &(struct oled_cfg){.layout = 1});
    v = (struct indicators){.keys = (1u<<2)|(1u<<9), .mv = 3500};
    scene("layout1-h32", &v, &(struct oled_cfg){.layout = 1, .height = OLED_H32});
    v = (struct indicators){.wired = true, .player = 3, .mv = 4100, .locked = true};
    scene("layout2", &v, &(struct oled_cfg){.layout = 2});
    v = (struct indicators){.transport = TRANSPORT_BLE, .turbo = true, .macros = 0x15};
    scene("layout2-h32", &v, &(struct oled_cfg){.layout = 2, .height = OLED_H32});
    for (unsigned i = 0; i < 1024; ++i) canvas[i] = (uint8_t)(i * 31);
    scene("layout3", &(struct indicators){0}, &(struct oled_cfg){.layout = 3});
    for (unsigned i = 0; i < 1024; ++i) canvas[i] = (i / 128) % 2 ? 0xaa : 0x55;
    scene("layout3-h32", &(struct indicators){0}, &(struct oled_cfg){.layout = 3, .height = OLED_H32});
    memset(canvas, 0, sizeof(canvas));
    v = (struct indicators){.keys = (1u<<2)|(1u<<9), .socd = 2, .direction = 1,
        .player = 4, .transport = TRANSPORT_ESB};
    scene("classic-h32", &v, &(struct oled_cfg){.height = OLED_H32});
    v = (struct indicators){.keys = 0x3ffff, .mv = 4200, .active = 2, .player = 2,
        .socd = 1, .direction = 2, .macros = 0x3f, .transport = TRANSPORT_BLE, .turbo = true};
    scene("classic-full", &v, &classic);
    printf("]\n");
    return 0;
}
