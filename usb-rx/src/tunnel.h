/* SPDX-License-Identifier: MIT */
#pragma once
#include "air.h"
#include "airchunk.h"
/* Receiver side of the wireless config tunnel: forwards WebHID HX commands
   (opcodes 1-7) to the pad as chunked GP_CFG_REQ ACK payloads, reassembles the
   pad's GP_CFG_DATA reply, publishes it via match_usb_reply(), and acknowledges
   chunks with GP_CFG_ACK. One transaction at a time; a new command restarts. */
struct tunnel {
    enum { T_IDLE, T_SENDING, T_WAITING } phase;
    uint16_t token;
    uint8_t sent, got; /* chunk bitmasks */
    uint8_t req[CFG_MSG];
    struct cfg_assembly asm;
    uint64_t session;
    uint32_t started;
    uint32_t last_send; /* last request chunk queued; drives the retry round */
    unsigned pipe; /* target slot, learned from GP_LIVE */
};
void tunnel_reset(struct tunnel *t);
void tunnel_start(struct tunnel *t, const uint8_t q[CFG_MSG], uint64_t session,
                  uint32_t now);
void tunnel_pump(struct tunnel *t, uint32_t now);
/* Returns true when *ack was replaced with the GP_CFG_ACK for this chunk. */
bool tunnel_data(struct tunnel *t, unsigned pipe, const struct gp_frame *f,
                 uint32_t now, struct gp_frame *ack);
void tunnel_live(struct tunnel *t, unsigned pipe);
