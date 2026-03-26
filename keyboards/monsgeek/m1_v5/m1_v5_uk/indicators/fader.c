// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include <string.h>
#include "fader.h"

static inline bool rgb_eq(rgb_t a, rgb_t b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

static inline bool rgb_is_black(rgb_t c) {
    return !(c.r | c.g | c.b);
}

static uint8_t interp_channel(uint8_t origin, uint8_t target, uint32_t elapsed) {
    if (origin == target) return target;
    if (elapsed >= INDICATOR_FADE_MS) return target;
    return origin + (target - origin) * (int32_t)elapsed / INDICATOR_FADE_MS;
}

rgb_t fader_active_target(const fader_t *f) {
    for (int8_t i = FADER_NUM_LEVELS - 1; i >= f->min_level; i--) {
        if (!rgb_is_black(f->targets[i]))
            return f->targets[i];
    }
    return (rgb_t){0, 0, 0};
}

void fader_set(fader_t *f, uint8_t level, rgb_t color) {
    if (level >= FADER_NUM_LEVELS) return;
    f->targets[level] = color;
}

void fader_set_min_level(fader_t *f, uint8_t level) {
    if (level >= FADER_NUM_LEVELS) level = FADER_NUM_LEVELS - 1;
    f->min_level = level;
}

void fader_update(fader_t *f, uint32_t now) {
    rgb_t target = fader_active_target(f);

    /* Detect target change since last update — restart fade. */
    if (!rgb_eq(target, f->active)) {
        f->origin     = f->current;
        f->start_time = now;
        f->active     = target;
    }

    if (rgb_eq(f->current, target)) return;

    uint32_t elapsed = now - f->start_time;
    f->current.r = interp_channel(f->origin.r, target.r, elapsed);
    f->current.g = interp_channel(f->origin.g, target.g, elapsed);
    f->current.b = interp_channel(f->origin.b, target.b, elapsed);
}

bool fader_is_done(const fader_t *f) {
    return rgb_eq(f->current, fader_active_target(f));
}

bool fader_is_dark(const fader_t *f) {
    if (!rgb_is_black(f->current)) return false;
    for (uint8_t i = 0; i < FADER_NUM_LEVELS; i++) {
        if (!rgb_is_black(f->targets[i])) return false;
    }
    return true;
}

void fader_snap(fader_t *f) {
    rgb_t target = fader_active_target(f);
    f->current = target;
    f->origin  = target;
    f->active  = target;
}

void fader_init(fader_t *f, uint8_t led) {
    memset(f, 0, sizeof(*f));
    f->led = led;
}

/* ------------------------------------------------------------------ */
/* Fader registry                                                      */
/* ------------------------------------------------------------------ */

static fader_t pool[FADER_POOL_SIZE];
static uint8_t pool_count = 0;

fader_t *fader_register(uint8_t led) {
    for (uint8_t i = 0; i < pool_count; i++) {
        if (pool[i].led == led)
            return &pool[i];
    }
    if (pool_count >= FADER_POOL_SIZE) return NULL;
    fader_t *f = &pool[pool_count++];
    fader_init(f, led);
    return f;
}

uint8_t  fader_count(void) { return pool_count; }
fader_t *fader_at(uint8_t idx) { return &pool[idx]; }
