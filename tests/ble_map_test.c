/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ble_map.h"

static void check(const struct gp_input *p, const uint8_t expect[BLE_REPORT_SIZE])
{
    uint8_t out[BLE_REPORT_SIZE];
    assert(ble_map_encode(out, p) == BLE_REPORT_SIZE);
    if (memcmp(out, expect, BLE_REPORT_SIZE)) {
        printf("ble_map mismatch:\n got  ");
        for (unsigned i = 0; i < BLE_REPORT_SIZE; ++i) printf("%02x ", out[i]);
        printf("\n want ");
        for (unsigned i = 0; i < BLE_REPORT_SIZE; ++i) printf("%02x ", expect[i]);
        printf("\n");
        fflush(stdout);
        assert(0);
    }
}

int main(void)
{
    assert(ble_report_map_size == 84);
    const uint8_t neutral[BLE_REPORT_SIZE] = {0x00, 0x00, 0x08, 0x81, 0x81, 0x00, 0x00, 0x00, 0x00};
    uint8_t expect[BLE_REPORT_SIZE];

    check(&(struct gp_input){0}, neutral); /* neutral: hat null 8, triggers -127 */

    struct gp_input p = {.buttons = 0x1000}; /* A -> HID button 1 */
    memcpy(expect, neutral, sizeof(expect)); expect[0] = 0x02;
    check(&p, expect);

    p.buttons = 0x5000; /* A+X -> buttons 1 and 3 */
    expect[0] = 0x0a; check(&p, expect);

    p.buttons = 0x0800; /* AUX -> HID button 12 (top bit of the LE16 word) */
    expect[0] = 0x00; expect[1] = 0x10; check(&p, expect);

    p.buttons = 0x0008; memcpy(expect, neutral, sizeof(expect)); expect[2] = 2; check(&p, expect); /* right */
    p.buttons = 0x0009; expect[2] = 1; check(&p, expect);                                        /* up-right */
    p.buttons = 0x0002; expect[2] = 4; check(&p, expect);                                        /* down */

    p = (struct gp_input){.lt = 255, .rt = 255}; /* digital triggers full-scale */
    memcpy(expect, neutral, sizeof(expect)); expect[3] = 0x7f; expect[4] = 0x7f;
    check(&p, expect);

    p = (struct gp_input){.lx = INT16_MIN, .ly = INT16_MAX, .rx = 1, .ry = -1};
    memcpy(expect, neutral, sizeof(expect));
    expect[5] = 0x81; expect[6] = 0x7f; expect[7] = 0x7f; expect[8] = 0x81;
    check(&p, expect);

    /* SOCD-resolved direction mixes must read as a centered hat. */
    p = (struct gp_input){.buttons = 0x0003}; /* up+down */
    memcpy(expect, neutral, sizeof(expect)); check(&p, expect);
    p.buttons = 0x000c; /* left+right */
    check(&p, expect);

    puts("BLE gamepad report map vectors passed");
    return 0;
}
