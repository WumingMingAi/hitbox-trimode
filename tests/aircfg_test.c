#include "airchunk.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static struct gp_frame frm(uint16_t token, uint8_t ctrl, const uint8_t data[11])
{
    struct gp_frame f = {.type = GP_CFG_DATA, .data = {.cfg = {0}}};
    f.data.cfg.token = token;
    f.data.cfg.ctrl = ctrl;
    memcpy(f.data.cfg.data, data, 11);
    return f;
}

int main(void)
{
    uint8_t msg[CFG_MSG];
    for (unsigned i = 0; i < CFG_MSG; ++i)
        msg[i] = (uint8_t)(i * 7 + 3);

    struct gp_frame chunks[CFG_CHUNKS];
    cfg_chunks(0xbeef, msg, chunks);
    for (unsigned i = 0; i < CFG_CHUNKS; ++i) {
        assert(chunks[i].type == GP_CFG_DATA);
        assert(chunks[i].data.cfg.token == 0xbeef);
        assert((chunks[i].data.cfg.ctrl & 0x0f) == i);
        assert(((chunks[i].data.cfg.ctrl >> 6) & 1) == (i == 0));
        assert(((chunks[i].data.cfg.ctrl >> 7) & 1) == (i == CFG_CHUNKS - 1));
    }

    /* In-order assembly: byte-exact round trip, completes on the last chunk. */
    struct cfg_assembly a;
    cfg_assembly_reset(&a);
    for (unsigned i = 0; i < CFG_CHUNKS; ++i)
        assert(cfg_assembly_add(&a, &chunks[i]) == (i == CFG_CHUNKS - 1));
    assert(a.token == 0xbeef && memcmp(a.data, msg, CFG_MSG) == 0);

    /* Out-of-order arrival completes only on the last missing chunk. A chunk
       arriving before its SOF has no token context and is dropped by design,
       so the shuffle starts with chunk 0. */
    cfg_assembly_reset(&a);
    assert(!cfg_assembly_add(&a, &chunks[3]));
    assert(a.mask == 0 && a.token == 0);
    static const unsigned order[CFG_CHUNKS] = {0, 3, 5, 1, 2, 4};
    for (unsigned i = 0; i < CFG_CHUNKS; ++i) {
        bool done = cfg_assembly_add(&a, &chunks[order[i]]);
        assert(done == (i == CFG_CHUNKS - 1));
    }
    assert(memcmp(a.data, msg, CFG_MSG) == 0);

    /* Duplicate chunk: ignored, mask unchanged. */
    uint8_t mask = a.mask;
    assert(!cfg_assembly_add(&a, &chunks[2]));
    assert(a.mask == mask);

    /* Non-SOF chunk with a foreign token: ignored. */
    struct gp_frame foreign = frm(0x1234, 0x03, chunks[3].data.cfg.data);
    assert(!cfg_assembly_add(&a, &foreign));
    assert(a.token == 0xbeef && a.mask == mask);

    /* SOF chunk restarts the assembly with the new token. */
    struct gp_frame sof = frm(0x1234, 0x40, chunks[0].data.cfg.data);
    assert(!cfg_assembly_add(&a, &sof));
    assert(a.token == 0x1234 && a.mask == 1);

    /* A missing chunk never completes. */
    cfg_assembly_reset(&a);
    for (unsigned i = 0; i < CFG_CHUNKS; ++i)
        if (i != 3)
            cfg_assembly_add(&a, &chunks[i]);
    assert(a.mask == (0x3f & ~(1u << 3)));

    /* Every chunk survives the wire encode/decode round trip. */
    uint8_t wire[GP_WIRE_SIZE];
    struct gp_frame dec;
    for (unsigned i = 0; i < CFG_CHUNKS; ++i) {
        chunks[i].session = UINT64_C(0x0102030405060708);
        assert(gp_encode(wire, sizeof wire, &chunks[i]));
        assert(gp_decode(&dec, wire, sizeof wire));
        assert(dec.type == GP_CFG_DATA);
        assert(dec.data.cfg.token == 0xbeef);
        assert((dec.data.cfg.ctrl & 0x0f) == i);
        assert(memcmp(dec.data.cfg.data, chunks[i].data.cfg.data, 11) == 0);
    }

    puts("aircfg chunking and assembly vectors passed");
    return 0;
}
