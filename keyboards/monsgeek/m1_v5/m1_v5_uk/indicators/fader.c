// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "fader.h"

/* Board brightness fader state. */
static uint8_t  board_user_val    = 0;
static uint8_t  board_current_val = 0;
static uint32_t fade_last_time    = 0;
static bool     suspending        = false;
static uint32_t presleep_start    = 0;

uint8_t fade_toward(uint8_t current, uint8_t target, uint16_t elapsed_ms) {
    if (current == target) return current;
    uint16_t max_step = (uint16_t)255 * elapsed_ms / INDICATOR_FADE_MS;
    if (max_step < 1) max_step = 1;
    if (current < target) {
        uint8_t gap = target - current;
        return current + (gap > max_step ? max_step : gap);
    } else {
        uint8_t gap = current - target;
        return current - (gap > max_step ? max_step : gap);
    }
}

uint8_t  fader_get_board_user_val(void)        { return board_user_val; }
void     fader_set_board_user_val(uint8_t val)  { board_user_val = val; }
uint8_t  fader_get_board_current_val(void)     { return board_current_val; }
void     fader_set_board_current_val(uint8_t val) { board_current_val = val; }
bool     fader_is_suspending(void)             { return suspending; }
void     fader_set_suspending(bool s)          { suspending = s; }
uint32_t fader_get_presleep_start(void)        { return presleep_start; }
void     fader_set_presleep_start(uint32_t t)  { presleep_start = t; }
void     fader_reset_timestamp(void)           { fade_last_time = 0; }
