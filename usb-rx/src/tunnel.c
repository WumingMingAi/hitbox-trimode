/* SPDX-License-Identifier: MIT */
#include <zephyr/kernel.h>
#include "tunnel.h"
#include "match_usb.h"
#include <string.h>

/* The web polls each command for 2.5 s; this deadline answers r[6]=4 well
   inside that window when the air link is dead. */
enum { TUNNEL_DEADLINE_MS = 1500 };

void tunnel_reset(struct tunnel *t)
{
    t->phase = T_IDLE;
    t->sent = t->got = 0;
}

static void publish_error(struct tunnel *t)
{
    uint8_t reply[64] = {0};
    memcpy(reply, t->req, 6); /* HX, version, opcode, token echo */
    reply[6] = 4; /* wireless transfer timeout */
    reply[7] = 2; /* role echo: web keeps receiver-page context */
    match_usb_reply(reply);
}

void tunnel_start(struct tunnel *t, const uint8_t q[CFG_MSG], uint64_t session,
                  uint32_t now)
{
    if (!t->pipe)
        t->pipe = 1; /* default to slot 1 until GP_LIVE identifies the pad */
    memcpy(t->req, q, CFG_MSG);
    t->token = (uint16_t)(q[4] | (q[5] << 8));
    t->sent = t->got = 0;
    t->session = session;
    t->started = now;
    cfg_assembly_reset(&t->asm);
    if (!session) {
        /* Pad offline: answer immediately so the web stops polling early. */
        publish_error(t);
        t->phase = T_IDLE;
        return;
    }
    t->phase = T_SENDING;
}

void tunnel_pump(struct tunnel *t, uint32_t now)
{
    if (t->phase == T_IDLE)
        return;
    if (now - t->started >= TUNNEL_DEADLINE_MS) {
        publish_error(t);
        tunnel_reset(t);
        return;
    }
    if (t->phase == T_SENDING && t->sent != 0x3f) {
        struct gp_frame chunks[CFG_CHUNKS];
        cfg_chunks(t->token, t->req, chunks);
        for (unsigned i = 0; i < CFG_CHUNKS; ++i) {
            if (t->sent & (1u << i))
                continue;
            chunks[i].type = GP_CFG_REQ;
            chunks[i].session = t->session;
            if (!air_send_pipe((uint8_t)t->pipe, &chunks[i]))
                break; /* ACK FIFO backpressure; retry next tick */
            t->sent |= (uint8_t)(1u << i);
        }
        if (t->sent == 0x3f)
            t->phase = T_WAITING;
    }
}

bool tunnel_data(struct tunnel *t, unsigned pipe, const struct gp_frame *f,
                 uint32_t now, struct gp_frame *ack)
{
    ARG_UNUSED(now);
    if (t->phase == T_IDLE || pipe != t->pipe || f->data.cfg.token != t->token)
        return false;
    /* Duplicates and foreign-token chunks keep the current mask. */
    cfg_assembly_add(&t->asm, f);
    t->got = t->asm.mask;
    *ack = (struct gp_frame){
        .session = f->session,
        .type = GP_CFG_ACK,
        .data = {.cfg_ack = {.token = t->token, .mask = t->got}}
    };
    if (t->got == 0x3f) {
        match_usb_reply(t->asm.data);
        tunnel_reset(t);
    }
    return true;
}

void tunnel_live(struct tunnel *t, unsigned pipe)
{
    if (t->phase == T_IDLE)
        t->pipe = pipe;
}
