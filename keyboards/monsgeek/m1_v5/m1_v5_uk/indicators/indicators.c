// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "indicators.h"
#include "battery.h"

#ifdef WIRELESS_ENABLE
#include "wireless.h"
#include "module.h"
#include "usb_main.h"
#endif

hs_rgb_indicator_t hs_rgb_indicators[HS_RGB_INDICATOR_COUNT];

/* Caps lock fader (status LED, doesn't dim the board). */
uint8_t caps_lock_val    = 0;
uint8_t caps_lock_target = 0;

extern bool charging_state;

void hs_indicator_set_internal(uint8_t index, RGB rgb, uint32_t interval, uint8_t times, void (*cb)(uint8_t)) {
    /* Cancel any existing indicator on the same index. */
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].index == index) {
            hs_rgb_indicators[i].active = false;
            hs_rgb_indicators[i].timer  = 0;
        }
    }

    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (!hs_rgb_indicators[i].active) {
            hs_rgb_indicators[i].active      = true;
            hs_rgb_indicators[i].timer       = timer_read32();
            hs_rgb_indicators[i].interval    = interval;
            hs_rgb_indicators[i].times       = times * 2 - 1;
            hs_rgb_indicators[i].index       = index;
            hs_rgb_indicators[i].rgb         = rgb;
            hs_rgb_indicators[i].current_val = 0;
            hs_rgb_indicators[i].blink_cb    = cb;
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

bool indicators_any_blink_active(void) {
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].blink_cb != NULL)
            return true;
    }
    return false;
}

/* Frame callback — the ONLY place that manipulates LED brightness/colors
 * for indicators and board dimming.  All other code just sets target values
 * (confinfo.rgb_off, hs_rgb_indicators[], board_user_val, etc.). */
void rgb_matrix_hs_indicator(void) {
    static uint32_t fade_last_time = 0;

    /* Compute elapsed time since last frame for time-based fading. */
    uint32_t now = timer_read32();
    uint16_t elapsed_ms = fade_last_time ? timer_elapsed32(fade_last_time) : 1;
    fade_last_time = now;

    bool     suspending   = fader_is_suspending();
    uint8_t  board_val    = fader_get_board_current_val();
    uint8_t  board_dim    = INDICATOR_BOARD_DIM;
    uint8_t  board_user   = fader_get_board_user_val();

    /* When suspending (USB or wireless presleep), drive all targets to zero
     * so every fader fades out smoothly before power is cut. */
    if (suspending) {
        caps_lock_target = 0;
        bat_charge_target = (RGB){0, 0, 0};
        for (uint8_t i = 0; i < 10; i++) bat_query_target[i] = 0;
        for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
            if (hs_rgb_indicators[i].active) hs_rgb_indicators[i].times = 0;
        }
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
            bool connected = (*md_getp_state() == MD_STATE_CONNECTED) ||
                             (wireless_get_current_devs() == DEVS_USB && USB_DRIVER.state == USB_ACTIVE);
            if (connected) {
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
            /* Don't stop immediately — let current_val fade to 0 first. */
            if (hs_rgb_indicators[i].current_val == 0) {
                hs_rgb_indicators[i].active = false;
                hs_rgb_indicators[i].timer  = 0x00;
                if (hs_rgb_indicators[i].blink_cb != NULL)
                    hs_rgb_indicators[i].blink_cb(i);
                continue;
            }
        }

        uint8_t target_val = (hs_rgb_indicators[i].times > 0 && hs_rgb_indicators[i].times % 2) ? 255 : 0;
        hs_rgb_indicators[i].current_val = fade_toward(hs_rgb_indicators[i].current_val, target_val, elapsed_ms);
    }

    /* --- 2. Fade board brightness toward target -------------------------- */
    bool bat_query_visible = false;
    for (uint8_t i = 0; i < 10; i++) {
        if (bat_query_val[i] > 0 || bat_query_target[i] > 0) { bat_query_visible = true; break; }
    }
    if (suspending) {
        board_val = fade_toward(board_val, 0, elapsed_ms);
    } else {
        bool need_dim = (any_hs_active || bat_query_visible) && board_user > board_dim;
        const uint8_t *brightness_target = need_dim ? &board_dim : &board_user;
        board_val = fade_toward(board_val, *brightness_target, elapsed_ms);
    }
    fader_set_board_current_val(board_val);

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
        uint8_t v = hs_rgb_indicators[i].current_val;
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

    /* --- 5. Status LEDs (own faders, don't dim the board) --------------- */
    bat_charge_current.r = fade_toward(bat_charge_current.r, bat_charge_target.r, elapsed_ms);
    bat_charge_current.g = fade_toward(bat_charge_current.g, bat_charge_target.g, elapsed_ms);
    bat_charge_current.b = fade_toward(bat_charge_current.b, bat_charge_target.b, elapsed_ms);
    if (bat_charge_current.r | bat_charge_current.g | bat_charge_current.b) {
        rgb_matrix_set_color(HS_MATRIX_BLINK_INDEX_BAT, bat_charge_current.r, bat_charge_current.g, bat_charge_current.b);
    }

    caps_lock_val = fade_toward(caps_lock_val, caps_lock_target, elapsed_ms);
    if (caps_lock_val > 0) {
        rgb_matrix_set_color(HS_RGB_INDEX_CAPS, caps_lock_val, caps_lock_val, caps_lock_val);
    }

    /* --- 6. Battery query display (dims the board, fades per-LED) ------- */
    {
        uint8_t mi_index[10] = RGB_MATRIX_BAT_INDEX_MAP;
        for (uint8_t i = 0; i < 10; i++) {
            bat_query_val[i] = fade_toward(bat_query_val[i], bat_query_target[i], elapsed_ms);
            if (bat_query_val[i] > 0) {
                uint8_t bv = (uint16_t)bat_query_val[i] * bat_query_brightness[i] / 255;
                uint8_t r = (uint16_t)bat_query_color.r * bv / 255;
                uint8_t g = (uint16_t)bat_query_color.g * bv / 255;
                uint8_t b = (uint16_t)bat_query_color.b * bv / 255;
                rgb_matrix_set_color(mi_index[i], r, g, b);
            }
        }
    }

    /* --- 7. LED power management ---------------------------------------- */
#ifdef LED_POWER_EN_PIN
    if (!suspending) {
        bool leds_needed = board_val > 0
            || (bat_charge_current.r | bat_charge_current.g | bat_charge_current.b)
            || caps_lock_val > 0
            || bat_query_visible;
        if (!leds_needed) {
            for (int i = 0; i < HS_RGB_INDICATOR_COUNT && !leds_needed; i++) {
                if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].current_val > 0)
                    leds_needed = true;
            }
        }

        gpio_write_pin(LED_POWER_EN_PIN, leds_needed);
        gpio_write_pin(HS_LED_BOOSTING_PIN, leds_needed && !charging_state);
    }
#endif
}
