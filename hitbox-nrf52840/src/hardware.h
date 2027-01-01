/* SPDX-License-Identifier: MIT */
#pragma once
#include "board.h"
#include "config.h"
int radio_open(void);
void radio_close(void);
bool radio_step(const struct gp_input *pad, const struct engine *keys,
                const struct battery *bat, struct configuration *cfg,
                uint32_t us, uint32_t ms);
int wired_open(void);
bool wired_tick(const struct gp_input *pad, const struct engine *engine,
                struct configuration *c, const struct battery *bat, uint32_t ms);
bool wired_active(void);
int ble_open(void);
void ble_close(void);
bool ble_connected(void);
bool ble_step(const struct gp_input *pad, const struct engine *keys,
              const struct battery *bat, struct configuration *cfg, uint32_t ms);
bool ble_config_enter(void);
bool ble_config_active(void);
#include "display.h"
void accessory_update(const struct settings *s,const struct indicators *v,
                      const struct oled_cfg *o,const uint8_t canvas[1024],
                      const uint8_t key_pos[18][2],const uint8_t key_r[18],
                      const struct oled_pos *opos,uint32_t now,uint32_t idle,bool sleep);
unsigned wired_player(unsigned slot);
void radio_indicators(struct indicators *v,unsigned slot);
bool accessory_delivered(uint64_t session,uint16_t generation);
