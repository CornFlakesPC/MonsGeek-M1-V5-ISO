// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "indicators.h"

#ifdef WIRELESS_ENABLE
#include "wireless.h"
#include "module.h"
#include "lowpower.h"

static void wls_indicator_blink_cb(uint8_t idx) {
    (void)idx;
    if (*md_getp_state() == MD_STATE_CONNECTED) {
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
    hs_indicator_set_internal(index, rgb, interval, times, wls_indicator_blink_cb);
}
#endif
