/* SPDX-License-Identifier: MIT */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "protocol.h"
enum { BLE_REPORT_SIZE = 9 };
/* Encode the shared pad state into the 9-byte HID gamepad input report.
   Pure function, host-testable without any Zephyr dependency. */
size_t ble_map_encode(uint8_t out[BLE_REPORT_SIZE], const struct gp_input *p);
extern const uint8_t ble_report_map[];
extern const size_t ble_report_map_size;
