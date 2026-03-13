// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include <string.h>
#include "indicators.h"
#include "battery.h"

#include "wireless.h"
#include "module.h"
#include "usb_main.h"

hs_rgb_indicator_t hs_rgb_indicators[HS_RGB_INDICATOR_COUNT];


/* Layer overlay — per-LED color targets with per-LED interpolation.
 * layer_target[]: set by the overlay function each frame (zeroed first).
 * layer_current[]: interpolated toward target each frame per-channel.
 * layer_fader: global brightness (fade-in/out when overlay shows/hides).
 *
 * Per-LED interpolation means adding, removing, or recoloring individual
 * LEDs all fade smoothly without needing crossfade buffers. */
static RGB     layer_target[RGB_MATRIX_LED_COUNT] = {0};
static RGB     layer_current[RGB_MATRIX_LED_COUNT] = {0};
static fader_t layer_fader = {0};
static bool    layer_requested = false;

extern bool charging_state;

bool indicators_leds_needed(void) {
    /* Check values (something IS visible) and targets (something WANTS
     * to be visible).  Also check raw hardware state for conditions whose
     * fader targets are only set inside the frame callback. */
    if (fader_get_board_user_val() > 0 || fader_get_board_current_val() > 0)
        return true;
    if (charging_state)
        return true;
    if (bat_charge_r.value | bat_charge_g.value | bat_charge_b.value)
        return true;
    if (host_keyboard_led_state().caps_lock || indicators_caps_led_active()
        || layer_target[HS_RGB_INDEX_CAPS].r | layer_target[HS_RGB_INDEX_CAPS].g
        | layer_target[HS_RGB_INDEX_CAPS].b)
        return true;
    if (layer_requested || layer_fader.value > 0 || layer_fader.target > 0)
        return true;
    for (uint8_t i = 0; i < 10; i++) {
        if (bat_query_faders[i].value > 0 || bat_query_faders[i].target > 0)
            return true;
    }
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active)
            return true;
    }
    return false;
}

bool indicators_caps_led_active(void) {
    RGB *c = &layer_current[HS_RGB_INDEX_CAPS];
    return c->r | c->g | c->b;
}

void hs_indicator_set_internal(uint8_t index, RGB rgb, uint32_t interval, uint8_t times, void (*cb)(uint8_t)) {
    /* Cancel any existing indicator on the same index. */
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].index == index) {
            hs_rgb_indicators[i].active = false;
            hs_rgb_indicators[i].timer  = 0;
        }
    }

    /* Check if the layer overlay is currently showing this specific LED.
     * If so, start with a dark phase (even times) so the overlay color
     * fades out smoothly before the blink starts.  Otherwise start
     * bright (odd times) for immediate response. */
    bool led_is_lit = (index < RGB_MATRIX_LED_COUNT &&
                       (layer_current[index].r || layer_current[index].g || layer_current[index].b ||
                        layer_target[index].r  || layer_target[index].g  || layer_target[index].b));

    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (!hs_rgb_indicators[i].active) {
            hs_rgb_indicators[i].active   = true;
            hs_rgb_indicators[i].timer    = timer_read32();
            hs_rgb_indicators[i].interval = interval;
            hs_rgb_indicators[i].times    = (led_is_lit && interval > 0) ? times * 2 : times * 2 - 1;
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
        layer_target[led] = color;
}

void indicators_clear_layer(void) {
    memset(layer_target, 0, sizeof(layer_target));
}

void indicators_show_layer(void) {
    layer_requested = true;
}

void indicators_hide_layer(void) {
    layer_requested = false;
}

void indicators_restart_layer(void) {
    /* Reset per-LED interpolation state so all colors fade in fresh. */
    memset(layer_current, 0, sizeof(layer_current));
    memset(layer_target, 0, sizeof(layer_target));
    fader_snap(&layer_fader, 0);
}

bool indicators_is_connected(void) {
    return (*md_getp_state() == MD_STATE_CONNECTED) ||
           (wireless_get_current_devs() == DEVS_USB && USB_DRIVER.state == USB_ACTIVE);
}

/* Frame callback — the ONLY place that manipulates LED brightness/colors
 * for indicators and board dimming.  All other code just sets target values
 * (confinfo.rgb_off, hs_rgb_indicators[], board_user_val, etc.). */
void rgb_matrix_hs_indicator(void) {
    static uint32_t last_time = 0;
    uint32_t now = timer_read32();
    uint16_t elapsed_ms = last_time ? (uint16_t)(now - last_time) : 1;
    last_time = now;

    bool     suspending    = fader_is_suspending();
    uint8_t  board_user    = fader_get_board_user_val();
    bool     layer_visible = (layer_fader.value > 0 || layer_fader.target > 0);

    /* When suspending (USB or wireless presleep), drive all targets to zero
     * so every fader fades out smoothly before power is cut. */
    if (suspending) {
        layer_target[HS_RGB_INDEX_CAPS] = (RGB){0, 0, 0};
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

        /* Cancel remaining blink cycles immediately on connection so the
         * indicator fades out and the completion callback sees CONNECTED.
         * For USB mode the wireless module doesn't track connection state —
         * USB_ACTIVE from the ChibiOS driver is the equivalent signal. */
        if (hs_rgb_indicators[i].blink_cb != NULL && hs_rgb_indicators[i].times > 0) {
            if (indicators_is_connected()) {
                hs_rgb_indicators[i].times = 0;
            }
        }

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
    /* Suppress the layer overlay when blink indicators are active (NKRO
     * toggle, game mode, connection indicators, etc.).  The battery query
     * coexists with the layer overlay (they use different LEDs). */
    bool other_active = any_hs_active;
    uint8_t layer_brightness = (layer_requested && !other_active && !suspending) ? 255 : 0;
    fader_set_target(&layer_fader, layer_brightness, now);
    fader_update(&layer_fader, now);

    /* When the layer is being suppressed, don't let per-LED colors fade
     * in — force all targets to zero so everything fades out together. */
    if (layer_fader.target == 0) {
        memset(layer_target, 0, sizeof(layer_target));
    }

    /* Per-LED color interpolation: each channel steps toward its target.
     * This handles add, remove, and recolor of individual LEDs smoothly. */
    /* Inject caps lock color into the layer target for LED 52.
     * Priority: blink indicator > layer overlay > caps lock > off.
     * The keymap has already set layer_target[52] if the overlay wants it;
     * we only inject caps white when no overlay color is present. */
    {
        bool caps_on = !suspending && indicators_is_connected() && host_keyboard_led_state().caps_lock
            && !hs_indicator_active_for_index(HS_RGB_INDEX_CAPS);
        if (caps_on && !(layer_target[HS_RGB_INDEX_CAPS].r | layer_target[HS_RGB_INDEX_CAPS].g |
                         layer_target[HS_RGB_INDEX_CAPS].b)) {
            layer_target[HS_RGB_INDEX_CAPS] = (RGB){255, 255, 255};
        }
    }

    {
        uint16_t step = (uint16_t)255 * elapsed_ms / INDICATOR_FADE_MS;
        if (step < 1) step = 1;
        if (step > 255) step = 255;
        for (int i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
            RGB *c = &layer_current[i];
            RGB *t = &layer_target[i];
            if (c->r != t->r) c->r += (t->r > c->r) ? ((t->r - c->r > step) ? step : t->r - c->r)
                                                       : -((c->r - t->r > step) ? step : c->r - t->r);
            if (c->g != t->g) c->g += (t->g > c->g) ? ((t->g - c->g > step) ? step : t->g - c->g)
                                                       : -((c->g - t->g > step) ? step : c->g - t->g);
            if (c->b != t->b) c->b += (t->b > c->b) ? ((t->b - c->b > step) ? step : t->b - c->b)
                                                       : -((c->b - t->b > step) ? step : c->b - t->b);
        }
    }

    /* Check if any per-LED color is non-zero. */
    bool any_layer_color = false;
    for (int i = 0; i < RGB_MATRIX_LED_COUNT && !any_layer_color; i++) {
        if (layer_current[i].r || layer_current[i].g || layer_current[i].b)
            any_layer_color = true;
    }
    layer_visible = (layer_fader.value > 0 || layer_fader.target > 0) && any_layer_color;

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

    /* --- 5. Layer overlay LEDs (per-LED interpolated colors) ------------ */
    if (layer_visible) {
        uint8_t lv = layer_fader.value;
        for (int i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
            RGB *c = &layer_current[i];
            if (c->r || c->g || c->b) {
                /* Caps LED paints at full brightness (its target already
                 * encodes the desired color); all others dim with the
                 * layer fader for the overlay fade-in/out effect. */
                if (i == HS_RGB_INDEX_CAPS) {
                    rgb_matrix_set_color(i, c->r, c->g, c->b);
                } else {
                    rgb_matrix_set_color(i, (uint16_t)c->r * lv / 255,
                                            (uint16_t)c->g * lv / 255,
                                            (uint16_t)c->b * lv / 255);
                }
            }
        }
    }
    /* Caps LED may need painting even when the layer overlay isn't visible
     * (e.g. caps lock on without any overlay). */
    if (!layer_visible) {
        RGB *c = &layer_current[HS_RGB_INDEX_CAPS];
        if (c->r || c->g || c->b) {
            rgb_matrix_set_color(HS_RGB_INDEX_CAPS, c->r, c->g, c->b);
        }
    }

    /* --- 6. Status LEDs (own faders, don't dim the board) --------------- */
    fader_update(&bat_charge_r, now);
    fader_update(&bat_charge_g, now);
    fader_update(&bat_charge_b, now);
    if (bat_charge_r.value | bat_charge_g.value | bat_charge_b.value) {
        rgb_matrix_set_color(HS_MATRIX_BLINK_INDEX_BAT, bat_charge_r.value, bat_charge_g.value, bat_charge_b.value);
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
    if (!suspending) {
        bool leds_needed = indicators_leds_needed();

        gpio_write_pin(LED_POWER_EN_PIN, leds_needed);
        gpio_write_pin(HS_LED_BOOSTING_PIN, leds_needed && !charging_state);

        if (leds_needed && !rgb_matrix_is_enabled()) {
            rgb_matrix_enable_noeeprom();
        } else if (!leds_needed && rgb_matrix_is_enabled()) {
            rgb_matrix_disable_noeeprom();
            last_time = 0;  /* reset so next frame gets a clean delta */
        }
    }
}
