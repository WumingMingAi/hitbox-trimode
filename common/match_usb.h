/* SPDX-License-Identifier: MIT */
#pragma once
#include "match.h"
#include "protocol.h"
int match_usb_open(unsigned slots);
void match_usb_service(void);
unsigned match_usb_epoch(void);
bool match_usb_ready(void);
bool match_usb_submit(unsigned slot,const struct gp_input *pad);
unsigned match_usb_completions(unsigned slot);
uint32_t match_usb_lamp(unsigned slot);
/* Wireless config tunnel: deferred replies (pad's 64B HX answer, or an error)
   and the 'H','L' live mirror built from the pad's GP_LIVE frames. */
void match_usb_reply(const uint8_t r[64]);
void match_usb_live(const struct gp_live *l);
/* Hook installed by the receiver app: forward HX opcodes 1-7 over the air. */
extern void (*match_usb_config_request)(const uint8_t q[64]);
