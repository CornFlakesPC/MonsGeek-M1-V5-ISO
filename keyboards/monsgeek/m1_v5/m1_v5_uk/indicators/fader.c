// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "fader.h"

void fader_set_target(fader_t *f, uint8_t target, uint32_t now) {
    if (f->target == target) return;
    f->origin     = f->value;
    f->target     = target;
    f->start_time = now;
}

void fader_update(fader_t *f, uint32_t now) {
    if (f->value == f->target) return;
    uint32_t elapsed = now - f->start_time;
    if (elapsed >= INDICATOR_FADE_MS) {
        f->value = f->target;
        return;
    }
    int16_t range = (int16_t)f->target - (int16_t)f->origin;
    int32_t step  = (int32_t)range * (int32_t)elapsed / INDICATOR_FADE_MS;
    f->value = (uint8_t)((int16_t)f->origin + step);
}

void fader_snap(fader_t *f, uint8_t value) {
    f->value  = value;
    f->target = value;
    f->origin = value;
}

/* Board brightness state. */
static uint8_t  board_user_val = 0;
static fader_t  board_fader    = {0};
static bool     suspending     = false;
static uint32_t presleep_start = 0;

uint8_t  fader_get_board_user_val(void)           { return board_user_val; }
void     fader_set_board_user_val(uint8_t val)     { board_user_val = val; }
fader_t *fader_get_board(void)                    { return &board_fader; }
uint8_t  fader_get_board_current_val(void)        { return board_fader.value; }
void     fader_set_board_current_val(uint8_t val)  { fader_snap(&board_fader, val); }
bool     fader_is_suspending(void)                { return suspending; }
void     fader_set_suspending(bool s)             { suspending = s; }
uint32_t fader_get_presleep_start(void)           { return presleep_start; }
void     fader_set_presleep_start(uint32_t t)     { presleep_start = t; }
