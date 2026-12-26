/* SPDX-License-Identifier: MIT */
#pragma once
#include "board.h"
#include "config.h"
#include "protocol.h"
/* One-time bt_enable + HIDS init + settings_load on first call, then start
   advertising. Idempotent afterwards. */
int ble_open(void);
/* Stop advertising and drop the current link, if any. */
void ble_close(void);
/* True while a link carries an enabled HID notification subscription. */
bool ble_connected(void);
/* Gamepad mode: encode the pad state and notify it on change (dirty/retry
   logic inside). Config mode: service the GATT config transaction and pace
   the live notify. Returns true when a config COMMIT succeeded this tick. */
bool ble_step(const struct gp_input *pad, const struct engine *keys,
              const struct battery *bat, struct configuration *cfg, uint32_t ms);
/* Enter the BLE-only config mode (chord AUX+Start+LS): advertise HitBox-CFG
   with the config GATT service instead of HOGP. Main-loop context. */
bool ble_config_enter(void);
bool ble_config_active(void);
