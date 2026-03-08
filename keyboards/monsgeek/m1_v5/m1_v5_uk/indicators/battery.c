// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "battery.h"
#include "indicators.h"

RGB     bat_charge_current = {0};
RGB     bat_charge_target  = {0};
uint8_t bat_query_val[10]        = {0};
uint8_t bat_query_target[10]     = {0};
uint8_t bat_query_brightness[10] = {0};
RGB     bat_query_color          = {0};

#ifdef WIRELESS_ENABLE
#include "wireless.h"
#include "module.h"
#include "lowpower.h"

extern bool charging_state;
extern bool bat_full_flag;
extern bool lower_sleep;
extern bool rk_bat_req_flag;

void bat_indicators(void) {
    static uint32_t battery_process_time = 0;

    /* Charging LED color target — faded per-channel by the frame callback.
     * Yellow while charging, green when full, off when unplugged. */
    if (charging_state && !bat_full_flag) {
        bat_charge_target = (RGB){.r = 0xFF, .g = 0xFF, .b = 0x00};
    } else if (charging_state && bat_full_flag) {
        bat_charge_target = (RGB){.r = 0x00, .g = 0xFF, .b = 0x00};
    } else {
        bat_charge_target = (RGB){.r = 0x00, .g = 0x00, .b = 0x00};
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
    if (rk_bat_req_flag) {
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
                bat_query_target[i] = 255;
                bat_query_brightness[i] = 255;
            } else if (bat <= lo) {
                bat_query_target[i] = 0;
                bat_query_brightness[i] = 0;
            } else {
                bat_query_target[i] = 255;
                bat_query_brightness[i] = (uint16_t)(bat - lo) * 255 / 10;
            }
        }
    } else {
        for (uint8_t i = 0; i < 10; i++) {
            bat_query_target[i] = 0;
        }
    }
}
#endif
