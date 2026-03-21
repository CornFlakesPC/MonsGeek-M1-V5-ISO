// Copyright 2024 Su (@isuua)
// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

/* Wireless stack public API.
 *
 * This is the main include for board code — pulls in all sub-modules.
 * Key improvement: wireless_is_connected() provides unified connection
 * state without abusing the module's md_state for USB mode. */

#pragma once

#include "transport.h"
#include "sleep.h"
#include "module.h"
#include "smsg.h"

/* ------------------------------------------------------------------ */
/* Lifecycle                                                            */
/* ------------------------------------------------------------------ */

void wireless_init(void);

/* Main wireless task — call every main loop iteration.
 * Runs: sleep state machine, UART protocol, board post-task,
 * USB suspend tracking, battery polling. */
void wireless_task(void);

/* ------------------------------------------------------------------ */
/* Device management                                                    */
/* ------------------------------------------------------------------ */

/* Switch between USB/BT1-5/2G4.  Updates transport, module state,
 * EEPROM, and triggers the board callback for connection indicators. */
void    wireless_devs_change(uint8_t old_devs, uint8_t new_devs, bool reset);
uint8_t wireless_get_current_devs(void);

/* ------------------------------------------------------------------ */
/* Connection state                                                     */
/* ------------------------------------------------------------------ */

/* Unified connection check:
 * - USB mode: true when cable connected AND USB host active
 * - Wireless mode: true when module reports MD_STATE_CONNECTED
 * This replaces the old pattern of hacking md_getp_state() for USB. */
bool wireless_is_connected(void);

/* ------------------------------------------------------------------ */
/* Board callbacks (weak, override in board code)                       */
/* ------------------------------------------------------------------ */

/* Called after each device change — use for connection indicators,
 * EEPROM updates, etc. */
void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset);

/* Called at the end of each wireless_task iteration.
 * Use for activity tracking, periodic checks, etc.
 * Skipped during sleep (FADING/STOPPED/WAKING). */
void wireless_post_task(void);
