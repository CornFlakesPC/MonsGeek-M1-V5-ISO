// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "indicators.h"

#ifdef WIRELESS_ENABLE
#include "wireless.h"
#include "module.h"
#include "usb_main.h"
#include "lowpower.h"

static void wls_indicator_blink_cb(uint8_t idx) {
    (void)idx;
    bool connected = (*md_getp_state() == MD_STATE_CONNECTED) ||
                     (wireless_get_current_devs() == DEVS_USB && USB_DRIVER.state == USB_ACTIVE);
    if (connected) {
        led_wakeup();
    } else {
        /* All blinks exhausted without a connection — request sleep.
         * The lpwr_is_allow_timeout_hook blocks external timeouts while
         * blink indicators are active, so this callback is the primary
         * sleep trigger for the disconnected case. */
        lpwr_set_timeout_manual(true);
    }
}

void rgb_matrix_wls_indicator_set(uint8_t index, RGB rgb, uint32_t interval, uint8_t times) {
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (!hs_rgb_indicators[i].active || hs_rgb_indicators[i].blink_cb != wls_indicator_blink_cb)
            continue;

        if (hs_rgb_indicators[i].index == index) {
            /* Same device — already blinking on this LED, don't restart.
             * This prevents phase resets from redundant calls (e.g.
             * hs_modeio_detection + suspend_wakeup_init both triggering
             * wireless_devs_change_kb for the same device). */
            return;
        }

        /* Different device — fade the old indicator out smoothly.
         * Clear blink_cb so it doesn't fire the sleep trigger. */
        hs_rgb_indicators[i].times    = 0;
        hs_rgb_indicators[i].blink_cb = NULL;
    }
    hs_indicator_set_internal(index, rgb, interval, times, wls_indicator_blink_cb);
}
#endif
