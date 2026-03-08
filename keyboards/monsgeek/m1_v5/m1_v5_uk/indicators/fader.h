// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <stdint.h>
#include <stdbool.h>

/* Full fade (0→255) duration in milliseconds. */
#define INDICATOR_FADE_MS   200
/* Board brightness fraction when indicators are active (0-255 scale). */
#define INDICATOR_BOARD_DIM 50

/* Fade `current` toward `target` by an amount proportional to `elapsed_ms`.
 * Full sweep 0↔255 takes INDICATOR_FADE_MS milliseconds. */
uint8_t fade_toward(uint8_t current, uint8_t target, uint16_t elapsed_ms);

/* Board brightness fader — read/write accessors.
 * board_user_val:    the user's desired brightness (set by keys / init)
 * board_current_val: the fader output (applied each frame)
 * suspending:        when true, all targets are driven to zero */
uint8_t  fader_get_board_user_val(void);
void     fader_set_board_user_val(uint8_t val);
uint8_t  fader_get_board_current_val(void);
void     fader_set_board_current_val(uint8_t val);
bool     fader_is_suspending(void);
void     fader_set_suspending(bool s);
uint32_t fader_get_presleep_start(void);
void     fader_set_presleep_start(uint32_t t);
void     fader_reset_timestamp(void);
