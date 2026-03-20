// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "quantum.h"
#include "fader.h"

/* Charging LED — per-LED fader at level 0 (status). */
extern led_fader_t bat_charge_fader;

/* Battery query display (Fn+Space). */
extern fader_t bat_query_faders[10];
extern RGB     bat_query_color;

/* Update charging indicator and low-battery warning targets. */
void bat_indicators(void);

/* Update battery query display targets (call from frame callback). */
void bat_query_update(void);
