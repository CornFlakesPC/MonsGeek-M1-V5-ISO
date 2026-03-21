// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include QMK_KEYBOARD_H
#include "wireless.h"

#define WLS_DISCONNECT_TIMEOUT  (30 * 1000)
#define WLS_IDLE_TIMEOUT        (30 * 1000)

extern bool lower_sleep;
void     wls_activity_set_timer(uint32_t time);
uint32_t wls_activity_get_timer(void);
bool     wls_activity_hook(void);
