// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

/* Sleep state machine — manages the MCU low-power lifecycle.
 *
 * States:
 *   AWAKE   — normal operation
 *   FADING  — LEDs fading to black, waiting for fade completion
 *   STOPPED — MCU in stop mode, wakes on EXTI interrupt
 *   WAKING  — restoring hardware after wake
 *
 * The FADING state is interruptible: any key press aborts back to AWAKE.
 * Deep sleep (battery-critical) re-enters STOPPED until cable insertion. */

#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    SLEEP_AWAKE = 0,
    SLEEP_FADING,
    SLEEP_STOPPED,
    SLEEP_WAKING,
} sleep_state_t;

typedef enum {
    WAKE_NONE = 0,
    WAKE_MATRIX,
    WAKE_UART,
    WAKE_CABLE,
    WAKE_USB,
} wake_source_t;

/* ------------------------------------------------------------------ */
/* Public API                                                           */
/* ------------------------------------------------------------------ */

/* Runs the sleep state machine.  Call every main loop iteration. */
void          sleep_task(void);

/* Request a transition to sleep.  Ignored if already sleeping.
 * The request is deferred: actual FADING begins on the next sleep_task
 * call after all guards pass (no active blink indicators, not connected
 * to USB host, etc.). */
void          sleep_request(void);

/* Cancel a pending sleep request (e.g., new input arrived). */
void          sleep_cancel(void);

sleep_state_t sleep_get_state(void);

/* Wake source (set by EXTI callbacks during stop mode). */
void          sleep_set_wake_source(wake_source_t src);
wake_source_t sleep_get_wake_source(void);

/* Deep sleep mode (battery-critical).  When set, MCU re-enters stop
 * on matrix wake — only cable insertion or USB fully wakes. */
bool          sleep_is_deep(void);
void          sleep_set_deep(bool deep);

/* ------------------------------------------------------------------ */
/* Board callbacks (weak, override in board code)                       */
/* ------------------------------------------------------------------ */

/* Can sleep begin?  Return false to block (e.g., blink indicators
 * still running, USB host connected). */
bool sleep_board_can_sleep(void);

/* Are all LEDs fully dark?  Return false while faders are still
 * converging to zero. */
bool sleep_board_is_faded(void);

/* Called just before entering stop mode.  Cut LED power rails,
 * disable peripherals as needed. */
void sleep_board_prepare_stop(void);

/* Configure GPIO EXTI wake sources (cable detect pin, etc.).
 * Called from within lpwr_exti_init() before mcu_stop_mode(). */
void sleep_board_exti_setup(void);

/* Called after waking from stop mode.  Restore board state,
 * re-init indicators, etc. */
void sleep_board_wakeup(void);
