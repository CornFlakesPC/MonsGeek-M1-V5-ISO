// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "fader.h"

/* Battery query display (Fn+Space) — one fader per bar segment. */
extern fader_t *bat_query_faders[10];

/* Update battery query display targets (call from frame callback). */
void bat_query_update(void);
