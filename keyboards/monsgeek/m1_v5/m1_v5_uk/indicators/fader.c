// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include <string.h>
#include "fader.h"

/* ------------------------------------------------------------------ */
/* Helper: compare two RGB values.                                     */
/* ------------------------------------------------------------------ */
static inline bool rgb_eq(RGB a, RGB b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

static inline bool rgb_is_black(RGB c) {
    return !(c.r | c.g | c.b);
}

/* ------------------------------------------------------------------ */
/* Per-LED fader implementation.                                       */
/* ------------------------------------------------------------------ */

RGB led_fader_active_target(const led_fader_t *f) {
    for (int8_t i = LED_FADER_NUM_LEVELS - 1; i >= f->min_level; i--) {
        if (!rgb_is_black(f->targets[i]))
            return f->targets[i];
    }
    return (RGB){0, 0, 0};
}

/* Interpolate a single channel toward its target. */
static uint8_t interp_channel(uint8_t origin, uint8_t target, uint32_t elapsed) {
    if (origin == target) return target;
    if (elapsed >= INDICATOR_FADE_MS) return target;
    int16_t range = (int16_t)target - (int16_t)origin;
    int32_t step  = (int32_t)range * (int32_t)elapsed / INDICATOR_FADE_MS;
    return (uint8_t)((int16_t)origin + step);
}

void led_fader_set(led_fader_t *f, uint8_t level, RGB color, uint32_t now) {
    if (level >= LED_FADER_NUM_LEVELS) return;

    RGB old_active = led_fader_active_target(f);
    f->targets[level] = color;
    RGB new_active = led_fader_active_target(f);

    if (!rgb_eq(old_active, new_active)) {
        /* Active target changed — restart fade from current position. */
        f->origin     = f->current;
        f->start_time = now;
    }
}

void led_fader_update(led_fader_t *f, uint32_t now) {
    RGB target = led_fader_active_target(f);
    if (rgb_eq(f->current, target)) return;

    uint32_t elapsed = now - f->start_time;
    f->current.r = interp_channel(f->origin.r, target.r, elapsed);
    f->current.g = interp_channel(f->origin.g, target.g, elapsed);
    f->current.b = interp_channel(f->origin.b, target.b, elapsed);
}

bool led_fader_is_done(const led_fader_t *f) {
    return rgb_eq(f->current, led_fader_active_target(f));
}

bool led_fader_is_dark(const led_fader_t *f) {
    if (!rgb_is_black(f->current)) return false;
    for (uint8_t i = 0; i < LED_FADER_NUM_LEVELS; i++) {
        if (!rgb_is_black(f->targets[i])) return false;
    }
    return true;
}

void led_fader_snap(led_fader_t *f) {
    RGB target = led_fader_active_target(f);
    f->current = target;
    f->origin  = target;
}

void led_fader_set_min_level(led_fader_t *f, uint8_t level, uint32_t now) {
    if (level >= LED_FADER_NUM_LEVELS) level = LED_FADER_NUM_LEVELS - 1;
    if (f->min_level == level) return;

    RGB old_active = led_fader_active_target(f);
    f->min_level = level;
    RGB new_active = led_fader_active_target(f);

    if (!rgb_eq(old_active, new_active)) {
        f->origin     = f->current;
        f->start_time = now;
    }
}

void led_fader_init(led_fader_t *f, uint8_t led) {
    memset(f, 0, sizeof(*f));
    f->led = led;
}

/* ------------------------------------------------------------------ */
/* Scalar fader (unchanged — used for board brightness, layer fader,   */
/* battery query, etc.)                                                */
/* ------------------------------------------------------------------ */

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
