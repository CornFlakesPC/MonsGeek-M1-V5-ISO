// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <stdint.h>
#include <stdbool.h>

/* Every fade takes exactly this long, regardless of distance. */
#define INDICATOR_FADE_MS   200
/* Board brightness fraction when indicators are active (0-255 scale). */
#define INDICATOR_BOARD_DIM 50

/* Constant-time fader.  Any transition from any value to any other value
 * takes exactly INDICATOR_FADE_MS.  When the target changes, the current
 * position becomes the origin and the fade restarts from there. */
typedef struct {
    uint8_t  value;       // current output
    uint8_t  target;      // desired output
    uint8_t  origin;      // value when the current fade started
    uint32_t start_time;  // timestamp when target last changed
} fader_t;

/* Set a new target.  If the target actually changed, records the current
 * position as the origin and starts a new fade from `now`. */
void fader_set_target(fader_t *f, uint8_t target, uint32_t now);

/* Advance the fader.  Linearly interpolates between origin and target
 * over INDICATOR_FADE_MS.  Call once per frame with the current time. */
void fader_update(fader_t *f, uint32_t now);

/* Snap the fader to a value immediately (no fade). */
void fader_snap(fader_t *f, uint8_t value);

/* Board brightness fader — read/write accessors.
 * board_user_val: the user's desired brightness (set by keys / init)
 * suspending:     when true, all targets are driven to zero */
uint8_t  fader_get_board_user_val(void);
void     fader_set_board_user_val(uint8_t val);
fader_t *fader_get_board(void);
uint8_t  fader_get_board_current_val(void);
void     fader_set_board_current_val(uint8_t val);
bool     fader_is_suspending(void);
void     fader_set_suspending(bool s);
uint32_t fader_get_presleep_start(void);
void     fader_set_presleep_start(uint32_t t);
