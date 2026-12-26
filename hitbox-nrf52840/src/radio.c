/* SPDX-License-Identifier: MIT */
#include "air.h"
#include "aircfg.h"
#include "hardware.h"
#include "match.h"
#include "uplink.h"
#include <esb.h>
#include <zephyr/drivers/clock_control/nrf_clock_control.h>
#include <zephyr/kernel.h>
static struct uplink radio;
static struct configuration *aircfg_cfg;
/* Config frames are claimed before uplink sees them; everything else passes
   through untouched. Only fires inside uplink_step, so the static pointer is
   single-threaded. */
static bool radio_receive(struct gp_frame *f)
{
    while (air_receive(f)) {
        if (f->type == GP_CFG_REQ || f->type == GP_CFG_ACK) {
            aircfg_rx(f, radio.tx.session, aircfg_cfg, k_uptime_get_32());
            continue;
        }
        return true;
    }
    return false;
}
int radio_open(void)
{
    radio = (struct uplink){0};
    tx_reset(&radio.tx, GP_REBOOT);
    aircfg_reset();
    return air_start(false);
}
bool radio_step(const struct gp_input *pad, const struct engine *keys,
                const struct battery *bat, struct configuration *cfg,
                uint32_t us, uint32_t ms)
{
    bool changed = aircfg_tx(radio.tx.session, keys, bat, cfg, ms);
    aircfg_cfg = cfg;
    uplink_step(&radio,pad,us,ms,air_nonce,radio_receive,air_send);
    return changed;
}
void radio_close(void)
{
    /* Give the receiver an immediate neutral barrier. Its watchdog also covers
     * an unplug/busy radio or a lost final RESET. */
    if (radio.tx.session) {
        struct gp_frame reset = {radio.tx.session, GP_RESET, {.reset_reason=GP_USB_RESET}};
        if (air_send(&reset)) k_sleep(K_MSEC(2));
    }
    aircfg_reset();
    air_release();
}

void radio_indicators(struct indicators *v,unsigned slot)
{
    struct source *s=&radio.keys;
    v->player=player_number(s->active,s->led_valid ? s->led_mode : -1,slot);
    if (s->active && s->led_valid) {
        v->lamp_session=s->session; v->lamp_gen=s->led_gen;
        if ((!s->applied_valid || s->applied_gen!=s->led_gen) &&
            accessory_delivered(s->session,s->led_gen)) source_led_done(s,s->session,s->led_gen);
    }
}
