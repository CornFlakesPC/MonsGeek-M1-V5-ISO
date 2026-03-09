// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include <string.h>
#include "indicators.h"
#include "battery.h"

#ifdef WIRELESS_ENABLE
#include "wireless.h"
#include "module.h"
#include "usb_main.h"
#endif

hs_rgb_indicator_t hs_rgb_indicators[HS_RGB_INDICATOR_COUNT];

/* Caps lock fader (status LED, doesn't dim the board). */
fader_t caps_lock_fader = {0};

/* Layer overlay — per-LED colors with a shared fader for fade-in/out.
 * layer_requested tracks whether the layer SHOULD be shown (Fn held).
 * The frame callback suppresses the overlay while blink indicators are
 * active, then restores it automatically when they finish.
 *
 * Two color buffers enable crossfading between overlay modes: the
 * outgoing colors fade out while the incoming colors fade in. */
static RGB     layer_colors[RGB_MATRIX_LED_COUNT] = {0};
static fader_t layer_fader = {0};
static RGB     layer_prev[RGB_MATRIX_LED_COUNT] = {0};
static fader_t layer_prev_fader = {0};
static bool    layer_requested = false;

extern bool charging_state;

void hs_indicator_set_internal(uint8_t index, RGB rgb, uint32_t interval, uint8_t times, void (*cb)(uint8_t)) {
    /* Cancel any existing indicator on the same index. */
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].index == index) {
            hs_rgb_indicators[i].active = false;
            hs_rgb_indicators[i].timer  = 0;
        }
    }

    /* Check if the layer overlay is currently lighting this LED.
     * If so, start with a dark phase (even times) so the overlay color
     * fades out smoothly before the blink starts.  Otherwise start
     * bright (odd times) for immediate response. */
    bool led_is_lit = (index < RGB_MATRIX_LED_COUNT && layer_fader.value > 0 &&
                       (layer_colors[index].r || layer_colors[index].g || layer_colors[index].b));

    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (!hs_rgb_indicators[i].active) {
            hs_rgb_indicators[i].active   = true;
            hs_rgb_indicators[i].timer    = timer_read32();
            hs_rgb_indicators[i].interval = interval;
            hs_rgb_indicators[i].times    = led_is_lit ? times * 2 : times * 2 - 1;
            hs_rgb_indicators[i].index    = index;
            hs_rgb_indicators[i].rgb      = rgb;
            hs_rgb_indicators[i].blink_cb = cb;
            fader_snap(&hs_rgb_indicators[i].fader, 0);
            break;
        }
    }
}

void rgb_matrix_hs_indicator_set(uint8_t index, RGB rgb, uint32_t interval, uint8_t times) {
    hs_indicator_set_internal(index, rgb, interval, times, NULL);
}

void rgb_matrix_hs_set_remain_time(uint8_t index, uint8_t remain_time) {
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].index == index) {
            hs_rgb_indicators[i].times  = 0;
            hs_rgb_indicators[i].active = false;
            break;
        }
    }
}

bool hs_indicator_active_for_index(uint8_t index) {
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].index == index)
            return true;
    }
    return false;
}

bool indicators_any_active(void) {
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active) return true;
    }
    return false;
}

bool indicators_any_blink_active(void) {
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].blink_cb != NULL)
            return true;
    }
    return false;
}

void indicators_set_layer_key(uint8_t led, RGB color) {
    if (led < RGB_MATRIX_LED_COUNT)
        layer_colors[led] = color;
}

void indicators_clear_layer(void) {
    memset(layer_colors, 0, sizeof(layer_colors));
}

void indicators_show_layer(void) {
    layer_requested = true;
}

void indicators_hide_layer(void) {
    layer_requested = false;
}

void indicators_restart_layer(void) {
    /* Crossfade: copy current colors to the outgoing buffer and start
     * fading them out, then clear the incoming buffer for new colors
     * which will fade in from zero. */
    uint32_t now = timer_read32();
    memcpy(layer_prev, layer_colors, sizeof(layer_colors));
    fader_snap(&layer_prev_fader, layer_fader.value);
    fader_set_target(&layer_prev_fader, 0, now);
    memset(layer_colors, 0, sizeof(layer_colors));
    fader_snap(&layer_fader, 0);
}

bool indicators_is_connected(void) {
#ifdef WIRELESS_ENABLE
    return (*md_getp_state() == MD_STATE_CONNECTED) ||
           (wireless_get_current_devs() == DEVS_USB && USB_DRIVER.state == USB_ACTIVE);
#else
    return true;
#endif
}

/* Frame callback — the ONLY place that manipulates LED brightness/colors
 * for indicators and board dimming.  All other code just sets target values
 * (confinfo.rgb_off, hs_rgb_indicators[], board_user_val, etc.). */
void rgb_matrix_hs_indicator(void) {
    uint32_t now = timer_read32();
    bool     suspending    = fader_is_suspending();
    uint8_t  board_user    = fader_get_board_user_val();
    bool     layer_visible = (layer_fader.value > 0 || layer_fader.target > 0);

    /* When suspending (USB or wireless presleep), drive all targets to zero
     * so every fader fades out smoothly before power is cut. */
    if (suspending) {
        fader_set_target(&caps_lock_fader, 0, now);
        fader_set_target(&bat_charge_r, 0, now);
        fader_set_target(&bat_charge_g, 0, now);
        fader_set_target(&bat_charge_b, 0, now);
        for (uint8_t i = 0; i < 10; i++)
            fader_set_target(&bat_query_faders[i], 0, now);
        for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
            if (hs_rgb_indicators[i].active) hs_rgb_indicators[i].times = 0;
        }
        fader_set_target(&layer_fader, 0, now);
    }

    bool any_hs_active = false;

    /* --- 1. Advance coarse blink timers & fade each indicator ----------- */
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (!hs_rgb_indicators[i].active) continue;

#ifdef WIRELESS_ENABLE
        /* Cancel remaining blink cycles immediately on connection so the
         * indicator fades out and the completion callback sees CONNECTED.
         * For USB mode the wireless module doesn't track connection state —
         * USB_ACTIVE from the ChibiOS driver is the equivalent signal. */
        if (hs_rgb_indicators[i].blink_cb != NULL && hs_rgb_indicators[i].times > 0) {
            if (indicators_is_connected()) {
                hs_rgb_indicators[i].times = 0;
            }
        }
#endif

        any_hs_active = true;

        /* interval == 0 means persistent (stays on until cancelled). */
        if (hs_rgb_indicators[i].interval > 0 &&
            timer_elapsed32(hs_rgb_indicators[i].timer) >= hs_rgb_indicators[i].interval) {
            hs_rgb_indicators[i].timer = timer_read32();

            if (hs_rgb_indicators[i].times) {
                hs_rgb_indicators[i].times--;
            }
        }

        if (hs_rgb_indicators[i].times <= 0) {
            /* Don't stop immediately — let the fader reach 0 first. */
            if (hs_rgb_indicators[i].fader.value == 0) {
                hs_rgb_indicators[i].active = false;
                hs_rgb_indicators[i].timer  = 0x00;
                if (hs_rgb_indicators[i].blink_cb != NULL)
                    hs_rgb_indicators[i].blink_cb(i);
                continue;
            }
        }

        uint8_t target_val = (hs_rgb_indicators[i].times > 0 && hs_rgb_indicators[i].times % 2) ? 255 : 0;
        fader_set_target(&hs_rgb_indicators[i].fader, target_val, now);
        fader_update(&hs_rgb_indicators[i].fader, now);
    }

    /* --- 2. Layer overlay + board brightness ----------------------------- */
    bool bat_query_visible = false;
    for (uint8_t i = 0; i < 10; i++) {
        fader_t *f = &bat_query_faders[i];
        if (f->value > 0 || f->target != f->value) { bat_query_visible = true; break; }
    }

    /* Suppress the layer overlay when blink indicators are active (NKRO
     * toggle, game mode, connection indicators, etc.).  The battery query
     * coexists with the layer overlay (they use different LEDs). */
    bool other_active = any_hs_active;
    uint8_t layer_target = (layer_requested && !other_active && !suspending) ? 255 : 0;
    fader_set_target(&layer_fader, layer_target, now);
    fader_update(&layer_fader, now);

    /* Outgoing crossfade buffer. */
    if (suspending) fader_set_target(&layer_prev_fader, 0, now);
    fader_update(&layer_prev_fader, now);
    bool prev_visible = (layer_prev_fader.value > 0);
    if (!prev_visible) memset(layer_prev, 0, sizeof(layer_prev));

    layer_visible = (layer_fader.value > 0 || layer_fader.target > 0 || prev_visible);
    if (!layer_visible && !layer_requested) {
        memset(layer_colors, 0, sizeof(layer_colors));
    }

    /* Board dims when ANY indicator (including the layer overlay) is active. */
    uint8_t board_target;
    if (suspending) {
        board_target = 0;
    } else {
        bool need_dim = (other_active || layer_visible) && board_user > INDICATOR_BOARD_DIM;
        board_target = need_dim ? INDICATOR_BOARD_DIM : board_user;
    }

    /* --- 3. Apply board brightness ------------------------------------- */
    /* Board fader lives in fader.c — access via pointer. */
    fader_set_target(fader_get_board(), board_target, now);
    fader_update(fader_get_board(), now);
    uint8_t board_val = fader_get_board()->value;

    /* --- 3. Apply brightness to the effect engine ----------------------- */
    {
        HSV hsv = rgb_matrix_get_hsv();
        if (hsv.v != board_val) {
            rgb_matrix_sethsv_noeeprom(hsv.h, hsv.s, board_val);
        }
    }

    /* --- 4. Paint indicator LEDs at full brightness --------------------- */
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (!hs_rgb_indicators[i].active) continue;
        uint8_t v = hs_rgb_indicators[i].fader.value;
        if (v > 0) {
            uint8_t r = (uint16_t)hs_rgb_indicators[i].rgb.r * v / 255;
            uint8_t g = (uint16_t)hs_rgb_indicators[i].rgb.g * v / 255;
            uint8_t b = (uint16_t)hs_rgb_indicators[i].rgb.b * v / 255;

            if (hs_rgb_indicators[i].index == 0xFF) {
                rgb_matrix_set_color_all(r, g, b);
            } else {
                rgb_matrix_set_color(hs_rgb_indicators[i].index, r, g, b);
            }
        }
    }

    /* --- 5. Layer overlay LEDs (crossfade: outgoing then incoming) ------ */
    if (prev_visible) {
        uint8_t pv = layer_prev_fader.value;
        for (int i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
            if (layer_prev[i].r || layer_prev[i].g || layer_prev[i].b) {
                uint8_t r = (uint16_t)layer_prev[i].r * pv / 255;
                uint8_t g = (uint16_t)layer_prev[i].g * pv / 255;
                uint8_t b = (uint16_t)layer_prev[i].b * pv / 255;
                rgb_matrix_set_color(i, r, g, b);
            }
        }
    }
    if (layer_fader.value > 0) {
        uint8_t lv = layer_fader.value;
        for (int i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
            if (layer_colors[i].r || layer_colors[i].g || layer_colors[i].b) {
                uint8_t r = (uint16_t)layer_colors[i].r * lv / 255;
                uint8_t g = (uint16_t)layer_colors[i].g * lv / 255;
                uint8_t b = (uint16_t)layer_colors[i].b * lv / 255;
                rgb_matrix_set_color(i, r, g, b);
            }
        }
    }

    /* --- 6. Status LEDs (own faders, don't dim the board) --------------- */
    fader_update(&bat_charge_r, now);
    fader_update(&bat_charge_g, now);
    fader_update(&bat_charge_b, now);
    if (bat_charge_r.value | bat_charge_g.value | bat_charge_b.value) {
        rgb_matrix_set_color(HS_MATRIX_BLINK_INDEX_BAT, bat_charge_r.value, bat_charge_g.value, bat_charge_b.value);
    }

    {
        /* Caps lock indicator: boost that LED's brightness toward max white.
         * When off, the fader tracks board brightness so the LED blends with
         * the effect engine.  When on, it fades to 255 (full white).
         * We gate on connection state so stale USB LED data (before the host
         * sends SET_REPORT) doesn't cause a false trigger. */
        bool caps_on = !suspending && indicators_is_connected() && host_keyboard_led_state().caps_lock;
        fader_set_target(&caps_lock_fader, caps_on ? 255 : 0, now);
    }
    fader_update(&caps_lock_fader, now);
    if (caps_lock_fader.value > 0) {
        rgb_matrix_set_color(HS_RGB_INDEX_CAPS, caps_lock_fader.value, caps_lock_fader.value, caps_lock_fader.value);
    }

    /* --- 6. Battery query display (dims the board, fades per-LED) ------- */
    {
        uint8_t mi_index[10] = RGB_MATRIX_BAT_INDEX_MAP;
        for (uint8_t i = 0; i < 10; i++) {
            fader_update(&bat_query_faders[i], now);
            uint8_t v = bat_query_faders[i].value;
            if (v > 0) {
                uint8_t r = (uint16_t)bat_query_color.r * v / 255;
                uint8_t g = (uint16_t)bat_query_color.g * v / 255;
                uint8_t b = (uint16_t)bat_query_color.b * v / 255;
                rgb_matrix_set_color(mi_index[i], r, g, b);
            }
        }
    }

    /* --- 7. LED power management ---------------------------------------- */
#ifdef LED_POWER_EN_PIN
    if (!suspending) {
        bool leds_needed = board_val > 0
            || (bat_charge_r.value | bat_charge_g.value | bat_charge_b.value)
            || caps_lock_fader.value > 0
            || bat_query_visible
            || layer_visible;
        if (!leds_needed) {
            for (int i = 0; i < HS_RGB_INDICATOR_COUNT && !leds_needed; i++) {
                if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].fader.value > 0)
                    leds_needed = true;
            }
        }

        gpio_write_pin(LED_POWER_EN_PIN, leds_needed);
        gpio_write_pin(HS_LED_BOOSTING_PIN, leds_needed && !charging_state);
    }
#endif
}
