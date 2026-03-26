// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "quantum.h"

/* Set a wireless connection indicator (with sleep-trigger callback). */
void wls_indicator_set(uint8_t index, rgb_t rgb, uint32_t interval, uint8_t times);

/* Cancel all active wireless connection indicators (fade out, no callback). */
void wls_indicator_cancel_all(void);
