/* SPDX-License-Identifier: MIT */
#include <zephyr/fs/nvs.h>
#include "config.h"
#include <stddef.h>
extern struct nvs_fs match_fs;
#define fs match_fs
static bool writable;
int store_open(struct configuration *c)
{
    config_defaults(c);
    if (!fs.ready) return -EIO;
    writable=true;
    struct configuration stored=*c;
    ssize_t n=nvs_read(&fs,3,&stored,sizeof(stored));
    if (n==sizeof(stored) && config_valid(&stored)) { *c=stored; return 0; }
    /* v7 ends at key_r; the element positions stay at their defaults. */
    if (n==offsetof(struct configuration,key_r) && stored.version==6) {
        stored.version=8;
        if (config_valid(&stored)) { *c=stored; return 0; }
    }
    /* v7 (unreleased) already carries the radii; positions stay default. */
    if (n==offsetof(struct configuration,opos) && stored.version==7) {
        stored.version=8;
        if (config_valid(&stored)) { *c=stored; return 0; }
    }
    /* v5 ends at canvas; key_pos stays at its default grid. */
    if (n==offsetof(struct configuration,key_pos) && stored.version==5) {
        stored.version=8;
        if (config_valid(&stored)) { *c=stored; return 0; }
    }
    /* v4 ends at transport; oled, canvas and key_pos stay at their defaults. */
    if (n==offsetof(struct configuration,oled) && stored.version==4) {
        stored.version=8;
        if (config_valid(&stored)) { *c=stored; return 0; }
    }
    if (n==offsetof(struct configuration,eager) && stored.version==2) {
        stored.version=8;
        if (config_valid(&stored)) { *c=stored; return 0; }
    }
    /* v3 lacks the trailing transport byte; a prefix read matches its record. */
    if (n==offsetof(struct configuration,transport) && stored.version==3) {
        stored.version=8; stored.transport=TRANSPORT_ESB;
        if (config_valid(&stored)) { *c=stored; return 0; }
    }
    if (n!=-ENOENT) return -EINVAL;
    /* Record 1 is the exact 87-byte v1 record. Read it whole to verify its NVS CRC. */
    size_t legacy=offsetof(struct configuration,fx);
    if (nvs_read(&fs,1,&stored,legacy)==(ssize_t)legacy && stored.version==1) {
        stored.version=8;
        if (config_valid(&stored)) *c=stored;
    }
    return 0;
}
int store_save(const struct configuration *c)
{
    if (!writable) return -EIO;
    ssize_t n=nvs_write(&fs,3,c,sizeof(*c));
    return n==0 || n==sizeof(*c) ? 0 : -EIO;
}
