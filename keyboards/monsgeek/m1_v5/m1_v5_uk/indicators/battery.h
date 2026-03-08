// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "quantum.h"
#include "fader.h"

/* Charging LED fader state (yellow→green→off), one fader per channel. */
extern fader_t bat_charge_r;
extern fader_t bat_charge_g;
extern fader_t bat_charge_b;

/* Battery query display (Fn+Space). */
extern fader_t bat_query_faders[10];
extern uint8_t bat_query_brightness[10];
extern RGB     bat_query_color;

#ifdef WIRELESS_ENABLE
/* Update charging indicator and low-battery warning targets. */
void bat_indicators(void);

/* Update battery query display targets (call from frame callback). */
void bat_query_update(void);
#endif
