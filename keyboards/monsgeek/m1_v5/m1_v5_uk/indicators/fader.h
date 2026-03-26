// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "color.h"  /* rgb_t type */

/* Set INDICATOR_FADE_MS in config.h. */

/* Priority levels for the per-LED target stack (lowest → highest). */
#define FADER_LEVEL_STATUS    0   /* persistent state: caps lock, charging, battery bar */
#define FADER_LEVEL_OVERLAY   1   /* Fn layer highlights (Fn+Ctrl, Fn+Alt) */
#define FADER_LEVEL_INDICATOR 2   /* blink indicators: connection, toggle feedback, XTRA */
#define FADER_NUM_LEVELS      3

/* Per-LED fader with prioritized RGB target stack.  Targets can be set
 * freely at any time; the fader detects changes and starts a new fade
 * when fader_update() is called.  This means multiple fader_set() calls
 * within a frame only matter in their final state — intermediate
 * oscillations (e.g. clear→set) are invisible. */
typedef struct {
    uint8_t  led;                          /* RGB matrix LED index */
    rgb_t      current;                      /* interpolated color   */
    rgb_t      origin;                       /* color when fade started */
    rgb_t      active;                       /* cached active target from last update */
    rgb_t      targets[FADER_NUM_LEVELS];    /* priority stack, 0=lowest */
    uint8_t  min_level;                    /* ignore levels below this */
    uint32_t start_time;                   /* when active target last changed */
} fader_t;

/* Set a color target at the given priority level.  Takes effect at the
 * next fader_update() call — no immediate side effects. */
void fader_set(fader_t *f, uint8_t level, rgb_t color);

/* Set min_level (ignore levels below this).  Takes effect at the next
 * fader_update() call. */
void fader_set_min_level(fader_t *f, uint8_t level);

/* Return the highest non-black target at or above min_level,
 * or {0,0,0} if none. */
rgb_t fader_active_target(const fader_t *f);

/* Advance interpolation toward the active target.  Detects target
 * changes since the last update and starts a new fade if needed.
 * Call once per frame. */
void fader_update(fader_t *f, uint32_t now);

/* True when current == active target (fade complete). */
bool fader_is_done(const fader_t *f);

/* True when all targets are black AND current is black. */
bool fader_is_dark(const fader_t *f);

/* Snap current to active target immediately (no fade). */
void fader_snap(fader_t *f);

/* Initialize a fader for a specific LED index (zero-fills everything). */
void fader_init(fader_t *f, uint8_t led);

/* ------------------------------------------------------------------ */
/* Fader registry — one fader per LED, allocated from a static pool.  */
/* ------------------------------------------------------------------ */

/* Set FADER_POOL_SIZE in config.h. */

/* Get or create a fader for the given LED index. */
fader_t *fader_register(uint8_t led);

/* Pool iteration (for unified painting and sleep checks). */
uint8_t  fader_count(void);
fader_t *fader_at(uint8_t idx);
