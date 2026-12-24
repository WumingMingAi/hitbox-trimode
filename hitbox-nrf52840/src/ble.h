/* SPDX-License-Identifier: MIT */
#pragma once
#include "protocol.h"
/* One-time bt_enable + HIDS init + settings_load on first call, then start
   advertising. Idempotent afterwards. */
int ble_open(void);
/* Stop advertising and drop the current link, if any. */
void ble_close(void);
/* True while a link carries an enabled HID notification subscription. */
bool ble_connected(void);
/* Encode the pad state and notify it on change (dirty/retry logic inside). */
void ble_step(const struct gp_input *pad);
