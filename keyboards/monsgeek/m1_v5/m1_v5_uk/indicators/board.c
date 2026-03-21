// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "board.h"
#include "fader.h"  /* INDICATOR_FADE_MS */

/* Scalar brightness fader — private to this file.  Only the board
 * brightness needs a scalar 0-255 fader; everything else uses fader_t. */
typedef struct {
    uint8_t  value;
    uint8_t  target;
    uint8_t  origin;
    uint32_t start_time;
} effect_fader_t;

static uint8_t        user_val       = 0;
static effect_fader_t fader          = {0};
static bool           suspending     = false;
static uint32_t       presleep_start = 0;

uint8_t board_get_user_val(void)              { return user_val; }
void    board_set_user_val(uint8_t val)        { user_val = val; }
uint8_t board_get_current_val(void)           { return fader.value; }
void    board_set_current_val(uint8_t val)     { fader.value = val; fader.origin = val; }
bool    board_is_suspending(void)             { return suspending; }
void    board_set_suspending(bool s)          { suspending = s; }
uint32_t board_get_presleep_start(void)       { return presleep_start; }
void    board_set_presleep_start(uint32_t t)  { presleep_start = t; }

uint8_t board_update_fader(uint8_t target, uint32_t now) {
    if (fader.target != target) {
        fader.origin     = fader.value;
        fader.target     = target;
        fader.start_time = now;
    }
    if (fader.value != fader.target) {
        uint32_t elapsed = now - fader.start_time;
        if (elapsed >= INDICATOR_FADE_MS) {
            fader.value = fader.target;
        } else {
            fader.value = fader.origin + (fader.target - fader.origin) * (int32_t)elapsed / INDICATOR_FADE_MS;
        }
    }
    return fader.value;
}
