/* SPDX-License-Identifier: MIT */
#pragma once
#include "air.h"
#include "airchunk.h"
#include "board.h"
#include "config.h"
/* Pad side of the wireless config tunnel: reassemble GP_CFG_REQ chunks, run the
   standard config_command() transaction, stream the 64-byte reply back as
   GP_CFG_DATA chunks, and pace GP_LIVE telemetry. All in main-loop context. */
void aircfg_reset(void);
void aircfg_rx(const struct gp_frame *f, uint64_t session,
               struct configuration *cfg, uint32_t ms);
/* Returns true when a config COMMIT succeeded this tick (main loop rescans). */
bool aircfg_tx(uint64_t session, const struct engine *keys, const struct battery *bat,
               const struct configuration *cfg, uint32_t ms);
