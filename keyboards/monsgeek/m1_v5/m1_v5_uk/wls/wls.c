// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

/* Board-specific wireless hooks: activity tracking, sleep/wake
 * GPIO setup, and power-down sequencing.
 *
 * Implements the sleep_board_* callbacks from wireless/sleep.h
 * and the wireless activity tracking for idle/disconnect timeouts. */

#include "wls.h"
#include "indicators/indicators.h"
#include "indicators/board.h"
#include "usb_main.h"

static ioline_t col_pins[MATRIX_COLS] = MATRIX_COL_PINS;

/* ------------------------------------------------------------------ */
/* Wireless activity tracking                                          */
/* ------------------------------------------------------------------ */

static bool     last_connected   = false;
static uint32_t disconnect_timer = 0;
static uint32_t idle_timer       = 0;

void wls_activity_reset(void) {
    idle_timer = timer_read32();
}

void wls_activity_hook(bool override) {
    bool connected = wireless_is_connected();

    /* Detect connection state transitions.  Uses the unified
     * wireless_is_connected() which works for both USB (cable+host)
     * and wireless (module reports) — no more hacking md_getp_state.
     * Additionally, unconditionally run the state transition logic
     * if override is set. */
    if (connected != last_connected || override) {
        last_connected = connected;

        if (!connected) {
            disconnect_timer = timer_read32();
            idle_timer = 0;

            /* Start the connection indicator for asynchronous disconnects
             * (cable removal, module UART report, etc.).
             * wireless_devs_change_kb handles user-initiated device
             * switches separately. */
            if (!indicators_any_blink_active()) {
                extern void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset);
                wireless_devs_change_kb(wireless_get_current_devs(), wireless_get_current_devs(), false);
            }
        } else {
            disconnect_timer = 0;
            idle_timer = timer_read32();
        }
    }

    /* Timeout checks — each fires sleep exactly once. */
    if (disconnect_timer && timer_elapsed32(disconnect_timer) >= WLS_DISCONNECT_TIMEOUT) {
        disconnect_timer = 0;
        sleep_request();
    } else if (idle_timer && timer_elapsed32(idle_timer) >= WLS_IDLE_TIMEOUT) {
        idle_timer = 0;
        sleep_request();
    }
}

/* ------------------------------------------------------------------ */
/* Sleep board callbacks                                                */
/* ------------------------------------------------------------------ */

/* Can sleep begin?  Block while blink indicators are still running,
 * USB is connected to a host (host manages sleep via USB suspend),
 * or a pairing long-press is pending. */
bool sleep_board_can_sleep(void) {
    if (indicators_any_blink_active()) return false;
    extern bool wls_is_pair_pending(void);
    if (wls_is_pair_pending()) return false;
    /* When USB is connected to a host, don't self-sleep — the host
     * sends USB suspend when it wants the keyboard to sleep.
     * Wireless idle sleep is fine: the host reconnects on keypress. */
    extern bool charging_state;
    if (wireless_get_current_devs() == DEVS_USB &&
        USB_DRIVER.state == USB_ACTIVE && charging_state) return false;
    return true;
}

/* Are all LEDs fully dark? */
bool sleep_board_is_faded(void) {
    if (board_get_current_val() > 0) return false;
    for (uint8_t i = 0; i < fader_count(); i++) {
        if (!fader_is_dark(fader_at(i))) return false;
    }
    return true;
}

/* Configure GPIO EXTI wake sources before entering stop mode. */
void sleep_board_exti_setup(void) {
    /* In deep sleep, drive column pins high for matrix wake (ROW2COL). */
    if (sleep_is_deep()) {
#if DIODE_DIRECTION == ROW2COL
        for (uint8_t i = 0; i < ARRAY_SIZE(col_pins); i++) {
            if (col_pins[i] != NO_PIN) {
                setPinOutput(col_pins[i]);
                writePinHigh(col_pins[i]);
            }
        }
#endif
    }

    /* Cable insertion wakes the board from stop mode. */
    setPinInput(BAT_CABLE_PIN);
    waitInputPinDelay();
    palEnableLineEvent(BAT_CABLE_PIN, PAL_EVENT_MODE_RISING_EDGE);
}

/* EXTI callback — identify cable-detect wake source. */
void palcallback_cb(uint8_t line) {
    switch (line) {
        case PAL_PAD(BAT_CABLE_PIN):
            sleep_set_wake_source(WAKE_CABLE);
            break;
        default:
            break;
    }
}

/* Cut LED power before entering stop mode. */
void sleep_board_prepare_stop(void) {
    gpio_write_pin_low(LED_POWER_EN_PIN);
    gpio_write_pin_low(A9);
    gpio_write_pin_low(LED_BOOST_PIN);
}

/* Restore board state after waking from stop mode. */
void sleep_board_wakeup(void) {
    extern bool kb_locked;
    if (kb_locked) {
        /* Don't start a connection attempt — go straight back to sleep. */
        sleep_request();
        return;
    }

    /* Kick the activity tracker to re-connect. */
    wls_activity_hook(true);

    /* Reset for smooth fade-up from black. */
    board_set_suspending(false);
    board_set_current_val(0);
}
