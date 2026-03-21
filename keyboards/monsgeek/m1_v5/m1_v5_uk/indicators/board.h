// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <stdint.h>
#include <stdbool.h>

/* Set INDICATOR_BOARD_DIM in config.h. */

/* Board brightness fader — controls the RGB effect engine brightness.
 * Dims to INDICATOR_BOARD_DIM when indicators are active; fades to
 * zero before sleep.  user_val is the user's desired brightness
 * (set by RM_TOGG / RM_VALU / RM_VALD). */
uint8_t board_get_user_val(void);
void    board_set_user_val(uint8_t val);
uint8_t board_get_current_val(void);
void    board_set_current_val(uint8_t val);

/* Set the target and advance the fader.  Returns the current value
 * after interpolation.  The scalar brightness fader is private to
 * board.c — callers only interact via this function. */
uint8_t board_update_fader(uint8_t target, uint32_t now);

/* Suspend / presleep state.  When suspending is true, the frame
 * callback drives all targets to zero for a smooth fade-out. */
bool     board_is_suspending(void);
void     board_set_suspending(bool s);
uint32_t board_get_presleep_start(void);
void     board_set_presleep_start(uint32_t t);
