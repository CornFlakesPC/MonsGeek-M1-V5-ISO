// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "indicators.h"
#include "wireless.h"

static void wls_indicator_blink_cb(uint8_t idx) {
    (void)idx;
    if (wireless_is_connected()) {
        led_wakeup();
    } else {
        /* All blinks exhausted without a connection — request sleep.
         * sleep_board_can_sleep() blocks while blink indicators are active,
         * so this callback is the primary sleep trigger for the
         * disconnected case. */
        sleep_request();
    }
}

void wls_indicator_cancel_all(void) {
    for (int i = 0; i < INDICATOR_COUNT; i++) {
        if (indicators[i].active && indicators[i].blink_cb == wls_indicator_blink_cb) {
            indicators[i].times    = 0;
            indicators[i].blink_cb = NULL;
        }
    }
}

void wls_indicator_set(uint8_t index, rgb_t rgb, uint32_t interval, uint8_t times) {
    for (int i = 0; i < INDICATOR_COUNT; i++) {
        if (!indicators[i].active || indicators[i].blink_cb != wls_indicator_blink_cb)
            continue;

        if (indicators[i].fader->led == index) {
            /* Same device — only skip if the interval matches.  A different
             * interval means a mode change (e.g. normal → pairing), which
             * needs to restart the indicator with faster blinks. */
            if (indicators[i].interval == interval)
                return;
            indicators[i].times    = 0;
            indicators[i].blink_cb = NULL;
            break;
        }

        /* Different device — fade the old indicator out smoothly.
         * Clear blink_cb so it doesn't fire the sleep trigger. */
        indicators[i].times    = 0;
        indicators[i].blink_cb = NULL;
    }
    indicator_set_internal(index, rgb, interval, times, wls_indicator_blink_cb);
}
