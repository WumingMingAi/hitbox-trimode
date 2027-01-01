#include "config.h"
#include <assert.h>
#include <stdio.h>
#define K(i) (1u<<(i))
static int write_result;
static int save(const struct configuration *c) { assert(config_valid(c)); return write_result; }
static void config_test(void)
{
    struct configuration c; config_defaults(&c);
    struct editor e={0}; uint8_t q[64]={'H','X',1,CMD_BEGIN,12},r[64];
    config_command(&e,&c,q,r,save); assert(!r[6] && e.editing);
    struct profile p=c.profiles[2]; p.socd=SOCD_FIRST; p.debounce=10; p.map[13]=UNBOUND;
    q[3]=CMD_STAGE; q[7]=2; memcpy(q+10,&p,sizeof(p)); config_command(&e,&c,q,r,save);
    assert(!r[6] && !c.profiles[2].socd);
    q[3]=CMD_COMMIT; q[8]=2; q[9]=20; write_result=-1; config_command(&e,&c,q,r,save);
    assert(r[6]==3 && c.active==0 && !c.profiles[2].socd);
    write_result=0;config_command(&e,&c,q,r,save);assert(!r[6] && c.active==2 && c.divider_x10==20);
    q[3]=CMD_READ;config_command(&e,&c,q,r,save);assert(!memcmp(r+10,&p,sizeof(p)));
    q[7]=4;config_command(&e,&c,q,r,save);assert(r[6]);
    p.map[0]=ACTION_COUNT;assert(!profile_valid(&p));

    /* Canvas: staged pages land in the draft; COMMIT with the oled marker
       publishes both. Page 18 carries only the 52-byte remainder. */
    memset(q,0,sizeof(q));q[0]='H';q[1]='X';q[2]=1;
    q[3]=CMD_CANVAS_STAGE;q[7]=0;config_command(&e,&c,q,r,save);
    assert(r[6]==2); /* outside an editing session */
    q[3]=CMD_BEGIN;config_command(&e,&c,q,r,save);assert(!r[6] && e.editing);
    q[3]=CMD_CANVAS_STAGE;q[7]=0;memset(q+10,0x5a,54);config_command(&e,&c,q,r,save);
    assert(!r[6] && !memcmp(e.draft.canvas,q+10,54));
    q[7]=18;memset(q+10,0xa5,54);config_command(&e,&c,q,r,save);
    assert(!r[6] && !memcmp(e.draft.canvas+972,q+10,52));
    q[7]=19;config_command(&e,&c,q,r,save);assert(r[6]==2);
    q[3]=CMD_CANVAS_READ;q[7]=0;config_command(&e,&c,q,r,save);
    assert(!r[6] && !memcmp(r+10,c.canvas,54)); /* live canvas untouched before COMMIT */
    q[3]=CMD_COMMIT;q[8]=c.active;q[9]=c.divider_x10;q[36]=14;q[37]=2;q[38]=0x15;q[39]=1;
    config_command(&e,&c,q,r,save);
    assert(!r[6] && !memcmp(c.canvas,e.draft.canvas,OLED_CANVAS_BYTES) &&
           c.oled.layout==2 && c.oled.flags==0x15 && c.oled.height==1);
    q[3]=CMD_CANVAS_READ;q[7]=0;config_command(&e,&c,q,r,save);
    assert(!r[6] && r[10]==0x5a && r[63]==0x5a);
    q[3]=CMD_READ;q[7]=0;config_command(&e,&c,q,r,save);
    assert(!r[6] && r[36]==13 && r[37]==2 && r[38]==0x15 && r[39]==1);

    /* Key positions: one 54-byte message carries all 18 {x,y} pairs and radii. */
    memset(q,0,sizeof(q));q[0]='H';q[1]='X';q[2]=1;
    q[3]=CMD_KEYS_STAGE;config_command(&e,&c,q,r,save);
    assert(r[6]==2); /* outside a transaction */
    q[3]=CMD_BEGIN;config_command(&e,&c,q,r,save);assert(!r[6] && e.editing);
    q[3]=CMD_KEYS_STAGE;q[10]=5;q[11]=6;q[44]=120;q[45]=60;q[46]=1;q[63]=3;
    config_command(&e,&c,q,r,save);
    assert(!r[6] && e.draft.key_pos[0][0]==5 && e.draft.key_pos[0][1]==6 &&
           e.draft.key_pos[17][0]==120 && e.draft.key_pos[17][1]==60 &&
           e.draft.key_r[0]==1 && e.draft.key_r[17]==3 &&
           e.draft.key_r[1]==3); /* zero radii keep the draft defaults */
    q[3]=CMD_KEYS_STAGE;q[10]=128;q[11]=0; /* x out of range */
    config_command(&e,&c,q,r,save);
    assert(r[6]==2 && e.draft.key_pos[0][0]==5); /* rejected, draft intact */
    q[3]=CMD_KEYS_STAGE;q[10]=5;q[46]=4; /* radius out of range */
    config_command(&e,&c,q,r,save);
    assert(r[6]==2 && e.draft.key_r[0]==1);
    q[3]=CMD_COMMIT;q[8]=c.active;q[9]=c.divider_x10;
    config_command(&e,&c,q,r,save);
    assert(!r[6] && c.key_pos[0][0]==5 && c.key_pos[17][0]==120 &&
           c.key_r[0]==1 && c.key_r[17]==3);
    q[3]=CMD_KEYS_READ;config_command(&e,&c,q,r,save);
    assert(!r[6] && r[10]==5 && r[11]==6 && r[44]==120 && r[45]==60 && r[46]==1 && r[63]==3);

    /* OLED element positions: one 10-byte message, validated in range. */
    q[3]=CMD_OLED_STAGE;config_command(&e,&c,q,r,save);
    assert(r[6]==2); /* outside a transaction */
    q[3]=CMD_BEGIN;config_command(&e,&c,q,r,save);assert(!r[6] && e.editing);
    q[3]=CMD_OLED_STAGE;q[10]=5;q[11]=20;q[18]=30;q[19]=40;
    config_command(&e,&c,q,r,save);
    assert(!r[6] && e.draft.opos.mode_x==5 && e.draft.opos.socd_x==20 &&
           e.draft.opos.bar_x==30 && e.draft.opos.bar_y==40);
    q[3]=CMD_OLED_STAGE;q[19]=56; /* bar_y above the 55-row floor */
    config_command(&e,&c,q,r,save);
    assert(r[6]==2 && e.draft.opos.bar_y==40); /* rejected, draft intact */
    q[3]=CMD_COMMIT;q[8]=c.active;q[9]=c.divider_x10;
    config_command(&e,&c,q,r,save);
    assert(!r[6] && c.opos.mode_x==5 && c.opos.bar_x==30 && c.opos.bar_y==40);
    q[3]=CMD_OLED_READ;config_command(&e,&c,q,r,save);
    assert(!r[6] && r[10]==5 && r[11]==20 && r[18]==30 && r[19]==40);
}
int main(void)
{
    struct configuration c;config_defaults(&c);assert(config_valid(&c));
    struct profile p=c.profiles[0];p.debounce=1;
    /* Pin the indices the SOCD/axis tests rely on; the shipped default map
       follows the physical HitBox layout, not this test's arrangement. */
    p.map[0]=LEFT; p.map[1]=DOWN; p.map[2]=RIGHT; p.map[3]=UP;
    p.map[8]=A; p.map[9]=B; p.map[10]=RT; p.map[11]=LT;
    for (int mode=0;mode<4;mode++) {
        struct engine e={0}; p.socd=mode;
        engine_scan(&e,&p,K(0),0);
        assert(engine_scan(&e,&p,K(0),1).buttons==4);
        engine_scan(&e,&p,K(0)|K(2),2);
        assert(engine_scan(&e,&p,K(0)|K(2),3).buttons==(mode==2?8:mode==3?4:0));
        engine_scan(&e,&p,K(2),4);
        assert(engine_scan(&e,&p,K(2),5).buttons==8);
        e=(struct engine){0};
        engine_scan(&e,&p,K(1)|K(3),0);
        assert(engine_scan(&e,&p,K(1)|K(3),1).buttons==(mode==1?1:0));
    }
    struct engine e={0};
    uint32_t mask=K(0)|K(1)|K(8)|K(9)|K(10)|K(11);
    p.output=RIGHT_STICK;
    engine_scan(&e,&p,mask,UINT32_MAX);
    struct gp_input s=engine_scan(&e,&p,mask,0);
    assert(s.buttons==0x3000 && s.rx==-32768 && s.ry==-32768 && s.lt==255 && s.rt==255);
    p.output=LEFT_STICK;s=engine_scan(&e,&p,mask,1);assert(s.lx==-32768 && !s.rx);
    p.debounce=10;e=(struct engine){0};engine_scan(&e,&p,K(8),0);
    engine_scan(&e,&p,0,2);engine_scan(&e,&p,K(8),3);
    assert(!engine_scan(&e,&p,K(8),12).buttons);
    assert(engine_scan(&e,&p,K(8),13).buttons==0x1000);
    config_test();puts("SOCD, 18-key engine, debounce, profiles, canvas and NVS transaction contract passed");
}
