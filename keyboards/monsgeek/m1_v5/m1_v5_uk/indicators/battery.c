// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

/* Battery query display — 10-segment bar (Fn+Space) showing the
 * current battery percentage.  Each segment is a per-LED fader at
 * FADER_LEVEL_OVERLAY.  Color shifts from green to red as the
 * level drops.  Hidden while blink indicators are active. */

#include "battery.h"
#include "indicators.h"
#include "module.h"

fader_t *bat_query_faders[10];

extern bool rk_bat_req_flag;

/* Scale an RGB color by a fraction (0-255). */
static RGB rgb_scale(RGB color, uint8_t frac) {
    return (RGB){
        (uint16_t)color.r * frac / 255,
        (uint16_t)color.g * frac / 255,
        (uint16_t)color.b * frac / 255,
    };
}

void bat_query_update(void) {
    if (rk_bat_req_flag && !indicators_any_active()) {
        uint8_t bat = *md_getp_bat();

        /* Pick bar color based on battery level thresholds. */
        RGB color;
        if (bat >= BAT_QUERY_LEVEL1_VAL) {
            color = (RGB){BAT_QUERY_LEVEL1_COLOR};
        } else if (bat >= BAT_QUERY_LEVEL2_VAL) {
            color = (RGB){BAT_QUERY_LEVEL2_COLOR};
        } else {
            color = (RGB){BAT_QUERY_LEVEL3_COLOR};
        }

        /* Each segment covers 10%.  Full segments get the full color;
         * the partially-filled segment is scaled proportionally. */
        for (uint8_t i = 0; i < 10; i++) {
            uint8_t lo = i * 10;
            uint8_t hi = lo + 10;
            RGB target;
            if (bat >= hi) {
                target = color;
            } else if (bat <= lo) {
                target = (RGB){0, 0, 0};
            } else {
                target = rgb_scale(color, (uint16_t)(bat - lo) * 255 / 10);
            }
            fader_set(bat_query_faders[i], FADER_LEVEL_OVERLAY, target);
        }
    } else {
        /* Not requested or suppressed by indicators — fade out. */
        for (uint8_t i = 0; i < 10; i++) {
            fader_set(bat_query_faders[i], FADER_LEVEL_OVERLAY, (RGB){0, 0, 0});
        }
    }
}
