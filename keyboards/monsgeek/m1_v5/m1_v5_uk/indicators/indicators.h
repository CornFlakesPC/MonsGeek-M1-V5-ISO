// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "quantum.h"
#include "fader.h"

typedef struct {
    bool active;
    uint32_t timer;
    uint32_t interval;
    uint32_t times;
    uint8_t index;
    RGB rgb;
    fader_t fader;
    void (*blink_cb)(uint8_t);
} hs_rgb_indicator_t;

extern hs_rgb_indicator_t hs_rgb_indicators[HS_RGB_INDICATOR_COUNT];

/* Returns true if the caps/status LED is still visible (fading). */
bool indicators_caps_led_active(void);

/* Set a generic indicator (no completion callback). */
void rgb_matrix_hs_indicator_set(uint8_t index, RGB rgb, uint32_t interval, uint8_t times);

/* Set an indicator with a completion callback. */
void hs_indicator_set_internal(uint8_t index, RGB rgb, uint32_t interval, uint8_t times, void (*cb)(uint8_t));

/* Check whether an indicator is currently active on a given LED index. */
bool hs_indicator_active_for_index(uint8_t index);

/* Returns true if any indicator (blink or persistent) is active. */
bool indicators_any_active(void);

/* Returns true if any blink-callback indicator is still running. */
bool indicators_any_blink_active(void);

/* Layer overlay — lights up specific LEDs while a layer is active.
 * Colors are set per-LED by the keymap each frame; the indicators
 * module fades them in/out and dims the board while visible. */
void indicators_set_layer_key(uint8_t led, RGB color);
void indicators_clear_layer(void);
void indicators_show_layer(void);
void indicators_hide_layer(void);
void indicators_restart_layer(void);

/* Returns true when the device has an active connection to a host.
 * For wireless (BT/2.4G) this checks the module state; for USB it
 * checks the ChibiOS driver state. */
bool indicators_is_connected(void);

/* Returns true if any LED output is needed (current or requested).
 * Used by the frame callback for power/engine management, and by
 * matrix_scan_kb to re-enable the engine when it has been auto-disabled. */
bool indicators_leds_needed(void);

/* Master frame callback — call once per RGB matrix frame. */
void rgb_matrix_hs_indicator(void);
