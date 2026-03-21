// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "charge.h"
#include "indicators.h"

#include "wireless.h"
#include "module.h"
#include "lowpower.h"

fader_t *charge_fader;

extern bool charging_state;
extern bool bat_full_flag;
extern bool lower_sleep;

void charge_update(void) {
    static uint32_t deep_discharge_timer = 0;

    /* Latch the "full" state: once the charger reports full, stay there
     * until the cable is disconnected.  This prevents the indicator from
     * stuttering when the charger oscillates at the end of the cycle. */
    static bool latched_full = false;
    if (!charging_state) {
        latched_full = false;
    } else if (bat_full_flag) {
        latched_full = true;
    }

    /* Charger LED color: yellow while charging, green when full.
     * The green "full" indicator is hidden when the board is used purely
     * as a wired USB keyboard (DIP middle or USB profile connected). */
    extern bool dip_usb_only;
    bool usb_connected = (wireless_get_current_devs() == DEVS_USB) && indicators_is_connected();
    RGB color = {0, 0, 0};
    if (charging_state && !latched_full) {
        color = (RGB){0xFF, 0xFF, 0x00};
    } else if (charging_state && latched_full && !dip_usb_only && !usb_connected) {
        color = (RGB){0x00, 0xFF, 0x00};
    }
    fader_set(charge_fader, FADER_LEVEL_STATUS, color);

    /* Low-battery warning: red blink on the charge LED. */
    if (!charging_state && *md_getp_bat() <= BATTERY_CAPACITY_LOW) {
        if (!indicator_active_for_led(LED_INDEX_CHARGE))
            indicator_set(LED_INDEX_CHARGE, (RGB){0xFF, 0x00, 0x00}, 250, 1);

        /* Force sleep after 60s at 0% to protect the battery from
         * deep discharge.  The timer starts when we first see 0%. */
        if (*md_getp_bat() <= BATTERY_CAPACITY_STOP) {
            if (!deep_discharge_timer)
                deep_discharge_timer = timer_read32();
            if (timer_elapsed32(deep_discharge_timer) > 60000) {
                deep_discharge_timer = 0;
                lower_sleep          = true;
                lpwr_set_timeout_manual(true);
            }
        }
    } else {
        deep_discharge_timer = 0;
    }
}
