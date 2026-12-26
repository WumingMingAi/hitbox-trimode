/* SPDX-License-Identifier: MIT */
#include "aircfg.h"
#include "air.h"
#include <string.h>

/* Chunks are resent from the unacked tail after this silence; the whole
   transaction dies after the deadline (the receiver's own timeout answers
   r[6]=4 before the web's 2.5 s poll window closes). */
enum { CFG_RETRY_MS = 100, CFG_DEADLINE_MS = 2000, LIVE_MS = 60 };

static struct editor edit;
static struct cfg_assembly rx;
static uint8_t reply[CFG_MSG];
static uint8_t tx_sent, tx_acked;
static uint16_t tx_token;
static uint32_t tx_start, tx_last, last_live;
static bool tx_active, changed;

void aircfg_reset(void)
{
    edit = (struct editor){0};
    tx_active = false;
    changed = false;
    tx_sent = tx_acked = 0;
    rx.token = 0;
    rx.mask = 0;
}

void aircfg_rx(const struct gp_frame *f, uint64_t session,
               struct configuration *cfg, uint32_t ms)
{
    if (f->type == GP_CFG_REQ) {
        /* Only requests on the live session are honored. */
        if (!session || f->session != session)
            return;
        if (!cfg_assembly_add(&rx, f))
            return;
        config_command(&edit, cfg, rx.data, reply, store_save);
        tx_active = true;
        tx_sent = tx_acked = 0;
        tx_token = f->data.cfg.token;
        tx_start = tx_last = ms;
        if (rx.data[3] == CMD_COMMIT && reply[6] == 0)
            changed = true;
    } else if (f->type == GP_CFG_ACK && f->data.cfg_ack.token == tx_token) {
        tx_acked |= f->data.cfg_ack.mask;
        if (tx_acked == 0x3f)
            tx_active = false;
    }
}

static uint8_t next_unsent(uint8_t sent, uint8_t acked)
{
    uint8_t todo = (uint8_t)(~(sent | acked) & 0x3f);
    for (unsigned i = 0; i < CFG_CHUNKS; ++i)
        if (todo & (1u << i))
            return (uint8_t)i;
    return 0xff;
}

bool aircfg_tx(uint64_t session, const struct engine *keys, const struct battery *bat,
               const struct configuration *cfg, uint32_t ms)
{
    bool fired = changed;
    changed = false;
    if (!air_maintenance_active() && tx_active) {
        uint8_t idx = next_unsent(tx_sent, tx_acked);
        if (idx == 0xff) {
            if (ms - tx_last >= CFG_RETRY_MS) {
                /* Slide the window: everything acked counts as sent again. */
                tx_sent = tx_acked;
                tx_last = ms;
            }
        } else if (ms - tx_start >= CFG_DEADLINE_MS) {
            tx_active = false;
        } else {
            struct gp_frame out[CFG_CHUNKS];
            cfg_chunks(tx_token, reply, out);
            out[idx].session = session;
            if (air_send(&out[idx])) {
                tx_sent |= (uint8_t)(1u << idx);
                tx_last = ms;
            }
        }
    }
    if (session && !tx_active && ms - last_live >= LIVE_MS) {
        struct gp_frame live = {
            .session = session,
            .type = GP_LIVE,
            .data = {.live = {
                .raw = keys->raw, .stable = keys->stable,
                .mv = bat->mv, .pin_mv = bat->pin_mv,
                .active = cfg->active, .source = bat->source,
                .locked = cfg->locked
            }}
        };
        if (air_send(&live))
            last_live = ms;
    }
    return fired;
}
