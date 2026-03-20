// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "color.h"  /* RGB type */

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

/* ------------------------------------------------------------------ */
/* Per-LED fader with prioritized RGB target stack.                    */
/* ------------------------------------------------------------------ */

#define LED_FADER_NUM_LEVELS 3  /* 0=status, 1=layer, 2=blink */

typedef struct {
    uint8_t  led;                              /* RGB matrix LED index */
    RGB      current;                          /* interpolated color   */
    RGB      origin;                           /* color when fade started */
    RGB      targets[LED_FADER_NUM_LEVELS];    /* priority stack, 0=lowest */
    uint8_t  min_level;                        /* ignore levels below this */
    uint32_t start_time;                       /* when active target last changed */
} led_fader_t;

/* Set a color target at the given priority level.  If this changes the
 * active target, the fade restarts from the current color. */
void led_fader_set(led_fader_t *f, uint8_t level, RGB color, uint32_t now);

/* Return the highest non-black target at or above min_level,
 * or {0,0,0} if none. */
RGB led_fader_active_target(const led_fader_t *f);

/* Advance interpolation toward the active target.  Call once per frame. */
void led_fader_update(led_fader_t *f, uint32_t now);

/* True when current == active target (fade complete). */
bool led_fader_is_done(const led_fader_t *f);

/* True when all targets are black AND current is black. */
bool led_fader_is_dark(const led_fader_t *f);

/* Snap current to active target immediately (no fade). */
void led_fader_snap(led_fader_t *f);

/* Set min_level.  If this changes the active target, the fade restarts. */
void led_fader_set_min_level(led_fader_t *f, uint8_t level, uint32_t now);

/* Convenience: initialize a fader for a specific LED index. */
void led_fader_init(led_fader_t *f, uint8_t led);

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
