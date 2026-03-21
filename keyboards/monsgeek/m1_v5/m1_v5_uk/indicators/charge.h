// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "fader.h"

/* Charger status LED — yellow while charging, green when full. */
extern fader_t *charge_fader;

/* Update charger status LED and low-battery warnings. */
void charge_update(void);
