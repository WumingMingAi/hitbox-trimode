/* SPDX-License-Identifier: MIT */
#ifndef GP_AIRCHUNK_H
#define GP_AIRCHUNK_H

#include "protocol.h"

/* A 64-byte HX config message travels as 6 GP_CFG_REQ (receiver->pad, ACK payload)
   or GP_CFG_DATA (pad->receiver, normal TX) chunks. Chunks 0-4 carry 11 bytes,
   chunk 5 carries the final 9. SOF/EOF are self-certified in ctrl by gp_valid_frame. */
enum { CFG_MSG = 64, CFG_CHUNKS = 6, CFG_CHUNK_BYTES = 11 };

static inline size_t cfg_chunk_len(unsigned idx) { return idx < CFG_CHUNKS - 1 ? 11 : 9; }

struct cfg_assembly {
    uint16_t token;
    uint8_t mask; /* bits 0-5: chunks received */
    uint8_t data[CFG_MSG];
};

static inline void cfg_assembly_reset(struct cfg_assembly *a)
{
    a->token = 0;
    a->mask = 0;
    memset(a->data, 0, sizeof a->data);
}

/* Feed one chunk. Returns true once all CFG_CHUNKS are present. A SOF chunk
   (idx 0) restarts the assembly and adopts its token; a non-SOF chunk with a
   foreign token or an already-set bit is ignored (duplicates are safe). */
static inline bool cfg_assembly_add(struct cfg_assembly *a, const struct gp_frame *f)
{
    unsigned idx = f->data.cfg.ctrl & 0x0f;
    if (idx == 0) {
        cfg_assembly_reset(a);
        a->token = f->data.cfg.token;
    } else if (f->data.cfg.token != a->token || (a->mask & (1u << idx)))
        return false;
    memcpy(a->data + idx * CFG_CHUNK_BYTES, f->data.cfg.data, cfg_chunk_len(idx));
    a->mask |= (uint8_t)(1u << idx);
    return a->mask == 0x3f;
}

/* Split a 64-byte HX message into GP_CFG_DATA chunks. Caller fills session. */
static inline void cfg_chunks(uint16_t token, const uint8_t msg[CFG_MSG],
                              struct gp_frame out[CFG_CHUNKS])
{
    for (unsigned i = 0; i < CFG_CHUNKS; ++i) {
        out[i] = (struct gp_frame){.type = GP_CFG_DATA, .data = {.cfg = {0}}};
        out[i].data.cfg.token = token;
        out[i].data.cfg.ctrl = (uint8_t)(i | (i == 0 ? 0x40 : 0) | (i == CFG_CHUNKS - 1 ? 0x80 : 0));
        memcpy(out[i].data.cfg.data, msg + i * CFG_CHUNK_BYTES, cfg_chunk_len(i));
    }
}

#endif
