// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include <string.h>
#include "indicators.h"
#include "board.h"

#include "wireless.h"
#include "module.h"
#include "usb_main.h"

indicator_t indicators[INDICATOR_COUNT];
fader_t *caps_fader;

static bool layer_requested = false;

extern bool charging_state;

bool indicators_leds_needed(void) {
    if (board_get_user_val() > 0 || board_get_current_val() > 0)
        return true;
    if (charging_state || host_keyboard_led_state().caps_lock || layer_requested)
        return true;
    for (uint8_t i = 0; i < fader_count(); i++) {
        if (!fader_is_dark(fader_at(i)))
            return true;
    }
    for (int i = 0; i < INDICATOR_COUNT; i++) {
        if (indicators[i].active)
            return true;
    }
    return false;
}

void indicator_set_internal(uint8_t index, RGB rgb, uint32_t interval, uint8_t times, void (*cb)(uint8_t)) {
    /* Cancel any existing indicator on the same LED and clear its
     * fader target so the new indicator can snap to its color. */
    for (int i = 0; i < INDICATOR_COUNT; i++) {
        if (indicators[i].active && indicators[i].fader->led == index) {
            indicators[i].active = false;
            indicators[i].timer  = 0;
            fader_set(indicators[i].fader, FADER_LEVEL_INDICATOR, (RGB){0, 0, 0});
        }
    }

    fader_t *f = fader_register(index);

    for (int i = 0; i < INDICATOR_COUNT; i++) {
        if (!indicators[i].active) {
            indicators[i].active   = true;
            indicators[i].timer    = timer_read32();
            indicators[i].interval = interval;
            indicators[i].times    = times * 2 - 1;  /* odd = bright first */
            indicators[i].fader    = f;
            indicators[i].rgb      = rgb;
            indicators[i].blink_cb = cb;
            /* Blink indicators snap to full brightness immediately so
             * the first visible transition is a fade DOWN.  Persistent
             * indicators (interval=0) fade in normally. */
            if (f && interval > 0) {
                fader_set(f, FADER_LEVEL_INDICATOR, rgb);
                fader_snap(f);
            }
            break;
        }
    }
}

void indicator_set(uint8_t index, RGB rgb, uint32_t interval, uint8_t times) {
    indicator_set_internal(index, rgb, interval, times, NULL);
}

bool indicator_active_for_led(uint8_t index) {
    for (int i = 0; i < INDICATOR_COUNT; i++) {
        if (indicators[i].active && indicators[i].fader->led == index)
            return true;
    }
    return false;
}

bool indicators_any_active(void) {
    for (int i = 0; i < INDICATOR_COUNT; i++) {
        if (indicators[i].active) return true;
    }
    return false;
}

bool indicators_any_blink_active(void) {
    for (int i = 0; i < INDICATOR_COUNT; i++) {
        if (indicators[i].active && indicators[i].blink_cb != NULL)
            return true;
    }
    return false;
}

void indicators_set_layer_key(uint8_t led, RGB color) {
    if (led >= RGB_MATRIX_LED_COUNT) return;
    fader_set(fader_register(led), FADER_LEVEL_OVERLAY, color);
}

void indicators_clear_layer(void) {
    for (uint8_t i = 0; i < fader_count(); i++)
        fader_set(fader_at(i), FADER_LEVEL_OVERLAY, (RGB){0, 0, 0});
}

void indicators_show_layer(void) {
    layer_requested = true;
}

void indicators_hide_layer(void) {
    layer_requested = false;
}

bool indicators_is_connected(void) {
    return (*md_getp_state() == MD_STATE_CONNECTED) ||
           (wireless_get_current_devs() == DEVS_USB && USB_DRIVER.state == USB_ACTIVE);
}

/* Frame callback — the ONLY place that manipulates LED brightness/colors
 * for indicators and board dimming.  All other code just sets target values
 * (confinfo.rgb_off, indicators[], board_user_val, etc.). */
void indicator_frame(void) {
    uint32_t now = timer_read32();

    bool    suspending = board_is_suspending();
    uint8_t board_user = board_get_user_val();

    /* When suspending, drive all fader targets to zero so everything
     * fades out smoothly before power is cut. */
    if (suspending) {
        for (uint8_t i = 0; i < fader_count(); i++) {
            fader_t *f = fader_at(i);
            for (uint8_t lvl = 0; lvl < FADER_NUM_LEVELS; lvl++)
                fader_set(f, lvl, (RGB){0, 0, 0});
        }
        for (int i = 0; i < INDICATOR_COUNT; i++) {
            if (indicators[i].active) indicators[i].times = 0;
        }
    }

    bool any_indicator_active = false;

    /* --- 1. Advance coarse blink timers --------------------------------- */
    for (int i = 0; i < INDICATOR_COUNT; i++) {
        if (!indicators[i].active) continue;

        /* Cancel remaining blink cycles immediately on connection. */
        if (indicators[i].blink_cb != NULL && indicators[i].times > 0) {
            if (indicators_is_connected()) {
                indicators[i].times = 0;
            }
        }

        /* Only suppress the overlay for indicators that are actively
         * showing — not ones that are just fading out (times == 0). */
        if (indicators[i].times > 0)
            any_indicator_active = true;

        fader_t *f = indicators[i].fader;

        /* interval == 0 means persistent (stays on until cancelled). */
        if (indicators[i].interval > 0 &&
            timer_elapsed32(indicators[i].timer) >= indicators[i].interval) {
            indicators[i].timer = timer_read32();

            if (indicators[i].times) {
                indicators[i].times--;
            }
        }

        if (indicators[i].times <= 0) {
            /* Set indicator level to black and wait for the fade to
             * complete before deactivating.  fader_is_done() returns
             * true once the fader has settled on whatever lower-priority
             * target is underneath (caps white, charge color, or black). */
            if (f) fader_set(f, FADER_LEVEL_INDICATOR, (RGB){0, 0, 0});
            if (!f || fader_is_done(f)) {
                indicators[i].active = false;
                indicators[i].timer  = 0x00;
                if (indicators[i].blink_cb != NULL)
                    indicators[i].blink_cb(i);
                continue;
            }
        } else {
            /* Blink between full color and near-black.  Staying above
             * {0,0,0} prevents fall-through to lower priority levels
             * (e.g. caps white bleeding through during the dark phase). */
            RGB target_color = (indicators[i].times % 2)
                                 ? indicators[i].rgb : (RGB){1, 1, 1};
            if (f) fader_set(f, FADER_LEVEL_INDICATOR, target_color);
        }
    }

    /* --- 2. Layer overlay ------------------------------------------------ */
    /* When suppressed, clear all overlay targets so they fade out. */
    if (!layer_requested || any_indicator_active || suspending) {
        for (uint8_t i = 0; i < fader_count(); i++)
            fader_set(fader_at(i), FADER_LEVEL_OVERLAY, (RGB){0, 0, 0});
    }

    /* Caps lock LED — FADER_LEVEL_STATUS tracks caps lock state. */
    {
        bool caps_on = !suspending && indicators_is_connected()
                       && host_keyboard_led_state().caps_lock;
        fader_set(caps_fader, FADER_LEVEL_STATUS, caps_on ? (RGB){255, 255, 255} : (RGB){0, 0, 0});
    }

    /* Board dims when any indicator or layer overlay is active. */
    bool layer_visible = layer_requested && !any_indicator_active && !suspending;
    uint8_t board_target;
    if (suspending) {
        board_target = 0;
    } else {
        bool need_dim = (any_indicator_active || layer_visible) && board_user > INDICATOR_BOARD_DIM;
        board_target = need_dim ? INDICATOR_BOARD_DIM : board_user;
    }

    /* --- 3. Board brightness -------------------------------------------- */
    uint8_t board_val = board_update_fader(board_target, now);
    {
        HSV hsv = rgb_matrix_get_hsv();
        if (hsv.v != board_val) {
            rgb_matrix_sethsv_noeeprom(hsv.h, hsv.s, board_val);
        }
    }

    /* --- 4. Update and paint all per-LED faders ------------------------- */
    for (uint8_t i = 0; i < fader_count(); i++) {
        fader_t *f = fader_at(i);
        fader_update(f, now);
        if (f->current.r | f->current.g | f->current.b) {
            rgb_matrix_set_color(f->led, f->current.r, f->current.g, f->current.b);
        }
    }

    /* --- 5. LED power management ---------------------------------------- */
    if (!suspending) {
        bool leds_needed = indicators_leds_needed();

        gpio_write_pin(LED_POWER_EN_PIN, leds_needed);
        gpio_write_pin(LED_BOOST_PIN, leds_needed && !charging_state);

        if (leds_needed && !rgb_matrix_is_enabled()) {
            rgb_matrix_enable_noeeprom();
        } else if (!leds_needed && rgb_matrix_is_enabled()) {
            rgb_matrix_disable_noeeprom();
        }
    }
}
