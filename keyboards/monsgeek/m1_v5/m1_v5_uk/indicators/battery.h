// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "quantum.h"

/* Charging LED fader state (yellow→green→off). */
extern RGB bat_charge_current;
extern RGB bat_charge_target;

/* Battery query display (Fn+Space). */
extern uint8_t bat_query_val[10];
extern uint8_t bat_query_target[10];
extern uint8_t bat_query_brightness[10];
extern RGB     bat_query_color;

#ifdef WIRELESS_ENABLE
/* Update charging indicator and low-battery warning targets. */
void bat_indicators(void);

/* Update battery query display targets (call from frame callback). */
void bat_query_update(void);
#endif
