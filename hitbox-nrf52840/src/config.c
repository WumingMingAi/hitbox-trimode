/* SPDX-License-Identifier: MIT */
#include "config.h"
#include <stddef.h>
_Static_assert(sizeof(struct profile) == 21, "profile wire format");
_Static_assert(offsetof(struct configuration, fx) == 87, "NVS schema v1");
_Static_assert(offsetof(struct configuration, canvas) == 418, "NVS schema v5");
_Static_assert(offsetof(struct configuration, key_pos) == 1442, "NVS schema v6");
_Static_assert(offsetof(struct configuration, key_r) == 1478, "NVS schema v7");
_Static_assert(offsetof(struct configuration, opos) == 1496, "NVS schema v8");
/* HX, version, command, token LE16, result, slot. Profile payload begins at 10. */
void config_command(struct editor *e, struct configuration *c, const uint8_t *q,
                    uint8_t *r, int (*save)(const struct configuration *))
{
    memset(r,0,HID_BYTES);
    memcpy(r,q,6);
    const unsigned slot=q[7];
    r[7]=slot;
    if (q[0]!='H' || q[1]!='X' || q[2]!=1) { r[6]=1; return; }
    switch (q[3]) {
    case CMD_FX_READ:
    case CMD_FX_STAGE: {
        if (slot>MACRO_COUNT || (q[3]==CMD_FX_STAGE && !e->editing)) { r[6]=2; break; }
        struct effects *fx=q[3]==CMD_FX_READ ? &c->fx : &e->draft.fx;
        void *record=slot ? (void *)&fx->macros[slot-1] : (void *)&fx->settings;
        size_t size=slot ? sizeof(struct macro) : sizeof(struct settings);
        _Static_assert(sizeof(struct macro)<=HID_BYTES-10 && sizeof(struct settings)==18,"HID records");
        if (q[3]==CMD_FX_READ) memcpy(r+10,record,size);
        else memcpy(record,q+10,size);
        break;
    }
    case CMD_CANVAS_READ:
    case CMD_CANVAS_STAGE: {
        /* The 1024-byte canvas travels in HID_BYTES-10 byte pages; the last
           page carries only the remainder (1024 - 18*54 = 52). */
        enum { CANVAS_PAGES = 19 };
        unsigned page = q[7];
        if (page >= CANVAS_PAGES) { r[6]=2; break; }
        unsigned len = page == CANVAS_PAGES-1 ?
            OLED_CANVAS_BYTES - (CANVAS_PAGES-1)*(HID_BYTES-10) : HID_BYTES-10;
        if (q[3]==CMD_CANVAS_READ) {
            memcpy(r+10, &c->canvas[page*(HID_BYTES-10)], len);
            break;
        }
        if (!e->editing) { r[6]=2; break; }
        memcpy(&e->draft.canvas[page*(HID_BYTES-10)], q+10, len);
        break;
    }
    case CMD_OLED_READ:
        memcpy(r+10, &c->opos, sizeof(c->opos));
        break;
    case CMD_OLED_STAGE: {
        if (!e->editing) { r[6]=2; break; }
        struct oled_pos p;
        memcpy(&p, q+10, sizeof(p));
        if (p.mode_x > 127 || p.socd_x > 127 || p.dir_x > 127 || p.prof_x > 127 ||
            p.player_x > 127 || p.lock_x > 127 || p.macro_x > 127 || p.macro_y > 58 ||
            p.bar_x > 127 || p.bar_y > 55) { r[6]=2; break; }
        e->draft.opos = p;
        break;
    }
    case CMD_KEYS_READ:
        memcpy(r+10, c->key_pos, 36); /* 18 x {x,y} */
        memcpy(r+46, c->key_r, 18);   /* per-key disc radius */
        break;
    case CMD_KEYS_STAGE: {
        if (!e->editing) { r[6]=2; break; }
        for (unsigned i=0; i<KEY_COUNT; ++i) {
            if (q[10+2*i] > 127 || q[11+2*i] > 63) { r[6]=2; break; }
            /* A zero radius keeps the draft value: older pages send only the
               36 position bytes and leave q[46..63] untouched. */
            if (q[46+i] > 3) { r[6]=2; break; }
            e->draft.key_pos[i][0]=q[10+2*i];
            e->draft.key_pos[i][1]=q[11+2*i];
            if (q[46+i]) e->draft.key_r[i]=q[46+i];
        }
        break;
    }
    case CMD_READ:
        r[32]=13; r[33]=c->eager; r[34]=c->locked; r[35]=c->neutral; r[31]=12; /* extended configuration capability */
        r[36]=13; /* OLED canvas capability (v1.3.0); r[31] must stay 12 for older pages */
        r[37]=c->oled.layout; r[38]=c->oled.flags; r[39]=c->oled.height;
        if (slot>=PROFILE_COUNT) { r[6]=2; break; }
        memcpy(r+10,&c->profiles[slot],sizeof(struct profile));
        break;
    case CMD_BEGIN:
        e->draft=*c; e->editing=true; break;
    case CMD_STAGE: {
        struct profile p;
        memcpy(&p,q+10,sizeof(p));
        if (!e->editing || slot>=PROFILE_COUNT || !profile_valid(&p)) { r[6]=2; break; }
        e->draft.profiles[slot]=p; break;
    }
    case CMD_COMMIT:
        if (!e->editing) { r[6]=2; break; }
        if (q[32]==13) { e->draft.eager=q[33]; e->draft.locked=q[34]; e->draft.neutral=q[35]; }
        if (q[36]==14) { e->draft.oled.layout=q[37]; e->draft.oled.flags=q[38]; e->draft.oled.height=q[39]; }
        e->draft.active=q[8]; e->draft.divider_x10=q[9];
        if (!config_valid(&e->draft)) { r[6]=2; break; }
        if (save(&e->draft)) { r[6]=3; break; }
        *c=e->draft; e->editing=false; break;
    case CMD_ABORT: e->editing=false; break;
    default: r[6]=1; break;
    }
    r[8]=c->active; r[9]=c->divider_x10;
}
