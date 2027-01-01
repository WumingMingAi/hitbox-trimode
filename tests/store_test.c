#include <assert.h>
#include <stdio.h>
#include <stddef.h>
#include <zephyr/fs/nvs.h>
#include "config.h"
struct nvs_fs match_fs={true};
static uint8_t legacy[87],current[sizeof(struct configuration)];
static ssize_t current_size=-ENOENT;
ssize_t nvs_read(struct nvs_fs *fs,uint16_t id,void *dst,size_t len)
{
    assert(fs==&match_fs && (id==1 || id==3)); /* RF record 2 is owned by match.c */
    if (id==3 && current_size<0) return current_size;
    size_t size=id==3 ? (size_t)current_size : sizeof(legacy);
    assert(size<=len);
    memcpy(dst,id==3?current:legacy,size);return size;
}
ssize_t nvs_write(struct nvs_fs *fs,uint16_t id,const void *src,size_t size)
{
    assert(fs==&match_fs && id==3 && size==sizeof(current));
    memcpy(current,src,size);current_size=size;return size;
}
int main(void)
{
    struct configuration c,loaded;config_defaults(&c);
    c.active=3;c.divider_x10=20;c.profiles[3].map[0]=NEXT_PROFILE;
    memcpy(legacy,&c,sizeof(legacy));legacy[0]=1;
    assert(store_open(&loaded)==0 && !memcmp(&c,&loaded,sizeof(c)));
    loaded.fx.settings.accessory=BINARY_LED; loaded.fx.settings.led_map[2]=3;
    loaded.profiles[3].map[0]=MACRO_1+5; c=loaded;
    current_size=offsetof(struct configuration,eager);memcpy(current,&loaded,current_size);current[0]=2;
    assert(!store_open(&loaded) && !memcmp(&c,&loaded,sizeof(c)));
    loaded.transport=TRANSPORT_BLE; c=loaded;
    current_size=offsetof(struct configuration,transport);memcpy(current,&loaded,current_size);current[0]=3;
    memset(&loaded,0,sizeof(loaded));
    assert(!store_open(&loaded) && loaded.version==8 && loaded.transport==TRANSPORT_ESB && !memcmp(&c,&loaded,offsetof(struct configuration,transport)));
    /* v4: oled and canvas migrate as zeros; the rest is byte-exact. */
    loaded.oled=(struct oled_cfg){.layout=2,.flags=0x15,.height=1};
    for (unsigned i=0;i<OLED_CANVAS_BYTES;i+=97) loaded.canvas[i]=1;
    c=loaded;
    current_size=offsetof(struct configuration,oled);memcpy(current,&loaded,current_size);current[0]=4;
    memset(&loaded,0,sizeof(loaded));
    assert(!store_open(&loaded) && loaded.version==8 &&
           !memcmp(&c,&loaded,offsetof(struct configuration,oled)) &&
           !loaded.oled.layout && !loaded.oled.flags && !loaded.oled.height && !loaded.canvas[97]);
    /* v5: key positions migrate from the default grid. */
    loaded.key_pos[0][0]=42; loaded.key_pos[0][1]=7;
    c=loaded;
    current_size=offsetof(struct configuration,key_pos);memcpy(current,&loaded,current_size);current[0]=5;
    memset(&loaded,0,sizeof(loaded));
    assert(!store_open(&loaded) && loaded.version==8 &&
           !memcmp(&c,&loaded,offsetof(struct configuration,key_pos)) &&
           loaded.key_pos[0][0]==2 && loaded.key_pos[0][1]==39);
    /* v6: the per-key disc radii migrate from their defaults. */
    loaded.key_r[0]=1; loaded.key_r[17]=3;
    c=loaded;
    current_size=offsetof(struct configuration,key_r);memcpy(current,&loaded,current_size);current[0]=6;
    memset(&loaded,0,sizeof(loaded));
    assert(!store_open(&loaded) && loaded.version==8 &&
           !memcmp(&c,&loaded,offsetof(struct configuration,key_r)) &&
           loaded.key_r[0]==3 && loaded.key_r[17]==2);
    /* v7: the element positions migrate from their defaults. */
    loaded.opos.bar_x=90; loaded.opos.bar_y=30;
    c=loaded;
    current_size=offsetof(struct configuration,opos);memcpy(current,&loaded,current_size);current[0]=7;
    memset(&loaded,0,sizeof(loaded));
    assert(!store_open(&loaded) && loaded.version==8 &&
           !memcmp(&c,&loaded,offsetof(struct configuration,opos)) &&
           loaded.opos.bar_x==0 && loaded.opos.bar_y==20);
    loaded.locked=loaded.neutral=loaded.eager=1;c=loaded;
    assert(!store_save(&loaded));memset(&loaded,0,sizeof(loaded));
    assert(!store_open(&loaded) && !memcmp(&c,&loaded,sizeof(c)));
    current_size=-EIO; /* an unreadable record leaves safe defaults */
    assert(store_open(&loaded)<0 && !loaded.fx.settings.accessory && loaded.active==0);
    puts("Legacy 87-byte profile migration, separate RF record, v2/v3/v4/v5/v6/v7 reboots and failed read passed");
}
