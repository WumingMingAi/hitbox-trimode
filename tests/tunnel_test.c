/* SPDX-License-Identifier: MIT */
/* Host test for the receiver tunnel: a lost request chunk forces a full
   re-send round, reply chunks assemble byte-exactly, a partial reply is
   left to the pad's own retry, and the deadline publishes r[6]=4. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "tunnel.h"

/* Air stub: records the frames that "arrive"; drop_mask drops one call by
   index, drop_all drops everything. */
static struct gp_frame sent[16];
static unsigned sent_count;
static uint32_t drop_mask;
static bool drop_all;
static uint8_t published[64];
static bool have_reply;

bool air_send_pipe(uint8_t pipe, const struct gp_frame *f)
{
    (void)pipe;
    bool drop = drop_all || (sent_count < 32 && (drop_mask & (1u << sent_count)));
    if (!drop && sent_count < 16)
        sent[sent_count] = *f;
    sent_count++;
    return true;
}

void match_usb_reply(const uint8_t r[64])
{
    memcpy(published, r, 64);
    have_reply = true;
}

static void lost_chunk_round(void)
{
    struct tunnel t = {0};
    uint8_t q[CFG_MSG];
    for (unsigned i = 0; i < CFG_MSG; ++i)
        q[i] = (uint8_t)i;
    tunnel_live(&t, 2); /* GP_LIVE identifies the pad's pipe */
    tunnel_start(&t, q, 42, 1000);
    assert(t.phase == T_SENDING && t.pipe == 2);

    drop_mask = 1u << 3; /* chunk 3 never reaches the pad */
    tunnel_pump(&t, 1000);
    assert(t.phase == T_WAITING && t.sent == 0x3f && sent_count == 6);

    tunnel_pump(&t, 1000 + 50); /* too early for a retry round */
    assert(t.phase == T_WAITING && sent_count == 6 && !have_reply);

    tunnel_pump(&t, 1000 + 100); /* silence window elapsed: re-arm */
    assert(t.phase == T_SENDING && t.sent == 0);
    drop_mask = 0;
    tunnel_pump(&t, 1000 + 100);
    assert(t.phase == T_WAITING && t.sent == 0x3f && sent_count == 12);

    /* The pad assembles the second round and answers byte-exactly. */
    const struct gp_frame *r2 = sent + (sent_count - CFG_CHUNKS);
    struct cfg_assembly pad;
    cfg_assembly_reset(&pad);
    for (unsigned i = 0; i < CFG_CHUNKS; ++i) {
        assert(r2[i].type == GP_CFG_REQ && r2[i].session == 42);
        cfg_assembly_add(&pad, &r2[i]);
    }
    assert(pad.mask == 0x3f && pad.token == t.token);
    uint8_t reply[CFG_MSG];
    for (unsigned i = 0; i < CFG_MSG; ++i)
        reply[i] = (uint8_t)(0xff - i);
    struct gp_frame chunks[CFG_CHUNKS];
    cfg_chunks(t.token, reply, chunks);
    for (unsigned i = 0; i < CFG_CHUNKS; ++i) {
        chunks[i].session = 42;
        struct gp_frame ack;
        assert(tunnel_data(&t, 2, &chunks[i], 0, &ack));
        assert(ack.type == GP_CFG_ACK && ack.data.cfg_ack.token == t.token);
        assert(ack.data.cfg_ack.mask & (1u << i));
    }
    assert(t.phase == T_IDLE && have_reply && !memcmp(published, reply, CFG_MSG));
}

static void partial_reply_stalls_retry(void)
{
    struct tunnel t = {0};
    uint8_t q[CFG_MSG] = {0};
    t.pipe = 1;
    tunnel_start(&t, q, 5, 0);
    sent_count = 0;
    drop_mask = 0;
    drop_all = false;
    have_reply = false;
    tunnel_pump(&t, 0);
    assert(t.phase == T_WAITING && sent_count == 6);

    /* The first two reply chunks land; the rest is the pad's retry to finish. */
    uint8_t reply[CFG_MSG];
    memset(reply, 0x5a, sizeof(reply));
    struct gp_frame chunks[CFG_CHUNKS];
    cfg_chunks(t.token, reply, chunks);
    for (unsigned i = 0; i < 2; ++i) {
        chunks[i].session = 5;
        struct gp_frame ack;
        assert(tunnel_data(&t, 1, &chunks[i], 0, &ack));
    }
    assert(t.got == 0x03);
    tunnel_pump(&t, 100);
    /* A live transaction must not be re-executed by a re-sent request. */
    assert(t.phase == T_WAITING && sent_count == 6);
}

static void deadline_and_offline(void)
{
    struct tunnel t = {0};
    uint8_t q[CFG_MSG] = {0};
    q[0] = 'H'; q[1] = 'X'; q[2] = 1; q[3] = 1; q[4] = 0x77; q[5] = 0x66;
    t.pipe = 1;
    tunnel_start(&t, q, 7, 2000);
    sent_count = 0;
    drop_mask = 0;
    drop_all = true;
    have_reply = false;
    tunnel_pump(&t, 2000);
    assert(t.phase == T_WAITING && sent_count == 6 && !have_reply);
    tunnel_pump(&t, 2000 + 1499); /* retries keep re-arming the round */
    assert(t.phase == T_SENDING && !have_reply);
    tunnel_pump(&t, 2000 + 1500); /* deadline publishes r[6]=4 first */
    assert(t.phase == T_IDLE && have_reply);
    assert(!memcmp(published, q, 6) && published[6] == 4 && published[7] == 2);

    /* A dead session answers immediately instead of waiting out the deadline. */
    drop_all = false;
    have_reply = false;
    tunnel_start(&t, q, 0, 3000);
    assert(t.phase == T_IDLE && have_reply && published[6] == 4);
}

int main(void)
{
    lost_chunk_round();
    partial_reply_stalls_retry();
    deadline_and_offline();
    puts("tunnel retransmit, partial stall, deadline and offline passed");
    return 0;
}
