// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "battery.h"
#include "indicators.h"

fader_t bat_charge_r = {0};
fader_t bat_charge_g = {0};
fader_t bat_charge_b = {0};
fader_t bat_query_faders[10] = {0};
RGB     bat_query_color      = {0};

#include "wireless.h"
#include "module.h"
#include "lowpower.h"

extern bool charging_state;
extern bool bat_full_flag;
extern bool lower_sleep;
extern bool rk_bat_req_flag;

void bat_indicators(void) {
    static uint32_t battery_process_time = 0;
    uint32_t now = timer_read32();

    /* Latch the "full" state: once the charger reports full, stay there
     * until the cable is disconnected.  This prevents the indicator from
     * stuttering when the charger oscillates at the end of the cycle. */
    static bool latched_full = false;
    if (!charging_state) {
        latched_full = false;
    } else if (bat_full_flag) {
        latched_full = true;
    }

    /* Charging LED color target — faded per-channel by the frame callback.
     * Yellow while charging, green when full.  The green "full" indicator
     * is hidden when the board is used purely as a wired USB keyboard
     * (DIP middle position or USB profile selected and connected). */
    extern bool dip_usb_only;
    bool usb_connected = (wireless_get_current_devs() == DEVS_USB) && indicators_is_connected();
    if (charging_state && !latched_full) {
        fader_set_target(&bat_charge_r, 0xFF, now);
        fader_set_target(&bat_charge_g, 0xFF, now);
        fader_set_target(&bat_charge_b, 0x00, now);
    } else if (charging_state && latched_full && !dip_usb_only && !usb_connected) {
        fader_set_target(&bat_charge_r, 0x00, now);
        fader_set_target(&bat_charge_g, 0xFF, now);
        fader_set_target(&bat_charge_b, 0x00, now);
    } else {
        fader_set_target(&bat_charge_r, 0x00, now);
        fader_set_target(&bat_charge_g, 0x00, now);
        fader_set_target(&bat_charge_b, 0x00, now);
    }

    if (!charging_state && *md_getp_bat() <= BATTERY_CAPACITY_LOW) {
        if (!hs_indicator_active_for_index(HS_MATRIX_BLINK_INDEX_BAT))
            rgb_matrix_hs_indicator_set(HS_MATRIX_BLINK_INDEX_BAT, (RGB){0xFF, 0x00, 0x00}, 250, 1);

        if (*md_getp_bat() <= BATTERY_CAPACITY_STOP) {
            if (!battery_process_time) {
                battery_process_time = timer_read32();
            }

            if (battery_process_time && timer_elapsed32(battery_process_time) > 60000) {
                battery_process_time = 0;
                lower_sleep          = true;
                lpwr_set_timeout_manual(true);
            }
        }
    } else {
        battery_process_time = 0;
    }
}

void bat_query_update(void) {
    uint32_t now = timer_read32();

    if (rk_bat_req_flag && !indicators_any_active()) {
        uint8_t bat = *md_getp_bat();

        if (bat >= IM_BAT_REQ_LEVEL1_VAL) {
            bat_query_color = (RGB){IM_BAT_REQ_LEVEL1_COLOR};
        } else if (bat >= IM_BAT_REQ_LEVEL2_VAL) {
            bat_query_color = (RGB){IM_BAT_REQ_LEVEL2_COLOR};
        } else {
            bat_query_color = (RGB){IM_BAT_REQ_LEVEL3_COLOR};
        }

        for (uint8_t i = 0; i < 10; i++) {
            uint8_t lo = i * 10;
            uint8_t hi = lo + 10;
            if (bat >= hi) {
                fader_set_target(&bat_query_faders[i], 255, now);
            } else if (bat <= lo) {
                fader_set_target(&bat_query_faders[i], 0, now);
            } else {
                /* Fractional bar — the fader target IS the brightness. */
                fader_set_target(&bat_query_faders[i], (uint16_t)(bat - lo) * 255 / 10, now);
            }
        }
    } else {
        for (uint8_t i = 0; i < 10; i++) {
            fader_set_target(&bat_query_faders[i], 0, now);
        }
    }
}
