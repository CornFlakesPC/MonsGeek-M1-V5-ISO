// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include QMK_KEYBOARD_H
#include "wireless.h"
#include "indicators/fader.h"

/* Disconnect timeout: if the module stays DISCONNECTED for this long,
 * request sleep.  Not reset by key presses — the board can't type
 * while disconnected anyway. */
#define WLS_DISCONNECT_TIMEOUT  (30 * 1000)

/* Idle timeout: if no user input while CONNECTED for this long,
 * request sleep to save battery.  Reset on every key press. */
#define WLS_IDLE_TIMEOUT        (30 * 1000)

/* Called from wireless_post_task every main loop iteration.
 * Tracks wireless module state transitions and timeouts. */
void wls_activity_hook(void);

/* Reset the idle timer (call on key press / user activity). */
void wls_activity_reset(void);
