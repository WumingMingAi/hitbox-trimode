/* SPDX-License-Identifier: MIT */
#include "ble_map.h"
#include <string.h>

/* Generic Desktop "Game Pad" report map: 12 buttons, hat switch, two digital
   triggers (Z/Rz) and four stick axes. Windows enumerates a device carrying
   this map as a generic HID game controller (joy.cpl / Steam Input). */
const uint8_t ble_report_map[] = {
    0x05, 0x01,                         /* Usage Page (Generic Desktop) */
    0x09, 0x05,                         /* Usage (Game Pad) */
    0xa1, 0x01,                         /* Collection (Application) */
    0x05, 0x09,                         /* Usage Page (Button) */
    0x19, 0x01, 0x29, 0x0c,             /* Usage 1..12 */
    0x15, 0x00, 0x25, 0x01,             /* Logical 0..1 */
    0x75, 0x01, 0x95, 0x0c, 0x81, 0x02, /* 12 data bits */
    0x75, 0x04, 0x95, 0x01, 0x81, 0x03, /* 4-bit pad */
    0x05, 0x01,                         /* Usage Page (Generic Desktop) */
    0x09, 0x39,                         /* Usage (Hat switch) */
    0x15, 0x00, 0x25, 0x07,             /* Logical 0..7, null is 8 */
    0x35, 0x00, 0x46, 0x3b, 0x01,       /* Physical 0..315 degrees */
    0x65, 0x14,                         /* Unit: degrees */
    0x75, 0x04, 0x95, 0x01, 0x81, 0x42, /* 4 data bits, null state */
    0x75, 0x04, 0x95, 0x01, 0x81, 0x03, /* 4-bit pad */
    0x09, 0x32, 0x09, 0x35,             /* Usage (Z, Rz) */
    0x15, 0x81, 0x25, 0x7f,             /* Logical -127..127 */
    0x75, 0x08, 0x95, 0x02, 0x81, 0x02, /* digital triggers */
    0x09, 0x30, 0x09, 0x31,             /* Usage (X, Y) */
    0x09, 0x33, 0x09, 0x34,             /* Usage (Rx, Ry) */
    0x75, 0x08, 0x95, 0x04, 0x81, 0x02, /* stick axes */
    0xc0                                /* End Collection */
};
const size_t ble_report_map_size = sizeof(ble_report_map);

/* gp_input.buttons carries XInput wButtons bit positions; re-map the 12
   non-d-pad bits onto HID button numbers 1..12 of the generic gamepad. */
static uint16_t button_word(const struct gp_input *p)
{
    static const struct { uint16_t bit; uint8_t hid; } map[] = {
        {0x1000, 1},  /* A */
        {0x2000, 2},  /* B */
        {0x4000, 3},  /* X */
        {0x8000, 4},  /* Y */
        {0x0100, 5},  /* LB */
        {0x0200, 6},  /* RB */
        {0x0020, 7},  /* Back */
        {0x0010, 8},  /* Start */
        {0x0040, 9},  /* LS click */
        {0x0080, 10}, /* RS click */
        {0x0400, 11}, /* Guide */
        {0x0800, 12}, /* AUX */
    };
    uint16_t out = 0;
    for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); ++i)
        if (p->buttons & map[i].bit) out |= 1u << map[i].hid;
    return out;
}

static uint8_t hat_value(uint16_t dpad)
{
    switch (dpad & 0xf) {
    case 0x1: return 0; /* up */
    case 0x9: return 1; /* up-right */
    case 0x8: return 2; /* right */
    case 0xa: return 3; /* down-right */
    case 0x2: return 4; /* down */
    case 0x6: return 5; /* down-left */
    case 0x4: return 6; /* left */
    case 0x5: return 7; /* up-left */
    default: return 8;  /* neutral / SOCD-resolved */
    }
}

static int8_t trigger(uint8_t t)
{
    int32_t v = (int32_t)t - 127;
    return v < -127 ? -127 : v > 127 ? 127 : (int8_t)v;
}

static int8_t axis(int16_t v) { return v < 0 ? -127 : v > 0 ? 127 : 0; }

size_t ble_map_encode(uint8_t out[BLE_REPORT_SIZE], const struct gp_input *p)
{
    uint16_t buttons = button_word(p);
    out[0] = (uint8_t)buttons;
    out[1] = (uint8_t)(buttons >> 8);
    out[2] = hat_value(p->buttons);
    out[3] = trigger(p->lt);
    out[4] = trigger(p->rt);
    out[5] = axis(p->lx);
    out[6] = axis(p->ly);
    out[7] = axis(p->rx);
    out[8] = axis(p->ry);
    return BLE_REPORT_SIZE;
}
