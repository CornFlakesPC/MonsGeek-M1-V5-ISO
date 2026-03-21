// Copyright 2024 Su (@isuua)
// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

/* Self-contained sleep state machine.
 *
 * AWAKE → FADING → STOPPED → WAKING → AWAKE
 *
 * Key improvements over the vendor lowpower.c:
 * - No hook explosion: 5 board callbacks with clear roles
 * - Non-blocking: deep sleep module command queued at fade start,
 *   UART flush checked non-blocking in FADING
 * - Interruptible fade: key press during FADING aborts to AWAKE
 * - Deep sleep logic is self-contained (no board hook setting state)
 */

#include "quantum.h"
#include "wireless.h"
#include "usb_main.h"

/* ------------------------------------------------------------------ */
/* State                                                                */
/* ------------------------------------------------------------------ */

static sleep_state_t state          = SLEEP_AWAKE;
static wake_source_t wake_source    = WAKE_NONE;
static bool          requested      = false;
static bool          deep           = false;
static uint32_t      fade_start     = 0;

/* ------------------------------------------------------------------ */
/* Hardware entry points (from lpwr_wb32.c)                             */
/* ------------------------------------------------------------------ */

void    lpwr_exti_init(void);
void    lpwr_clock_enable(void);
void    mcu_stop_mode(void);
extern void matrix_init_pins(void);
void    last_matrix_activity_trigger(void);

/* ------------------------------------------------------------------ */
/* Board callbacks (weak defaults)                                      */
/* ------------------------------------------------------------------ */

__attribute__((weak)) bool sleep_board_can_sleep(void)    { return true; }
__attribute__((weak)) bool sleep_board_is_faded(void)     { return true; }
__attribute__((weak)) void sleep_board_prepare_stop(void) {}
__attribute__((weak)) void sleep_board_exti_setup(void)   {}
__attribute__((weak)) void sleep_board_wakeup(void)       {}

/* ------------------------------------------------------------------ */
/* Public accessors                                                     */
/* ------------------------------------------------------------------ */

sleep_state_t sleep_get_state(void)                { return state; }
void          sleep_set_wake_source(wake_source_t s) { wake_source = s; }
wake_source_t sleep_get_wake_source(void)          { return wake_source; }
bool          sleep_is_deep(void)                  { return deep; }
void          sleep_set_deep(bool d)               { deep = d; }

void sleep_request(void) {
    requested = true;
}

void sleep_cancel(void) {
    requested = false;
}

/* ------------------------------------------------------------------ */
/* Stop mode entry/exit (hardware sequence)                             */
/* ------------------------------------------------------------------ */

static void enter_stop(void) {
    wake_source = WAKE_NONE;

    /* Configure EXTI wake sources under syslock. */
    chSysLock();
    lpwr_exti_init();
    chSysUnlock();

    /* Enter stop mode with interrupts disabled.
     * mcu_stop_mode() does WFI — CPU sleeps until EXTI fires.
     * On wake: restore clocks, re-init matrix pins. */
    chSysDisable();
    mcu_stop_mode();
    lpwr_clock_enable();
    matrix_init_pins();
    chSysEnable();
}

/* ------------------------------------------------------------------ */
/* 2.4G host suspend/resume callback                                    */
/* ------------------------------------------------------------------ */

void md_receive_host_cb(bool resume) {
    if (resume) {
        /* Host resumed — if we're sleeping, start waking up. */
        if (state != SLEEP_AWAKE) {
            state = SLEEP_WAKING;
        }
    } else {
        /* Host suspended — request sleep. */
        if (state == SLEEP_AWAKE) {
            sleep_request();
        }
    }
}

/* ------------------------------------------------------------------ */
/* Sleep state machine                                                  */
/* ------------------------------------------------------------------ */

void sleep_task(void) {
    switch (state) {

        /* ---------------------------------------------------------- */
        case SLEEP_AWAKE:
            if (!requested) break;

            /* Guard: board decides if sleep is allowed right now.
             * Common reasons to block: blink indicators still
             * running, USB host actively connected. */
            if (!sleep_board_can_sleep()) break;

            /* All guards passed — begin fade-down. */
            requested = false;
            state     = SLEEP_FADING;
            fade_start = timer_read32();

            /* Tell the board to start fading LEDs to zero.
             * The indicator system uses board_set_suspending(true)
             * to drive all fader targets to zero. */
            extern void board_set_suspending(bool s);
            board_set_suspending(true);

            /* Deep sleep: queue the module USB-switch command now.
             * The UART queue will drain during the ~200ms fade. */
            if (deep) {
                md_send_devctrl(MD_SND_CMD_DEVCTRL_USB);
            }
            break;

        /* ---------------------------------------------------------- */
        case SLEEP_FADING: {
            /* Abort on new user input since the fade started. */
            if (last_input_activity_elapsed() < timer_elapsed32(fade_start)) {
                extern void board_set_suspending(bool s);
                board_set_suspending(false);
                state = SLEEP_AWAKE;
                break;
            }

            /* Wait for all LEDs to reach zero. */
            if (!sleep_board_is_faded()) break;

            /* Wait for UART queue to drain (non-blocking). */
            if (smsg_is_busy()) {
                md_main_task();
                break;
            }

            /* Disconnect USB if in USB mode without cable.
             * (With cable = host connected, leave USB alone.) */
            extern bool charging_state;
            if (wireless_get_current_devs() == DEVS_USB && !charging_state) {
                if (USB_DRIVER.state != USB_STOP) {
                    usb_power_disconnect();
                    usbDisconnectBus(&USBD1);
                    usbStop(&USBD1);
                }
            }

            /* Board: cut LED power, disable peripherals. */
            sleep_board_prepare_stop();

            /* Disable QMK RGB and suspend. */
            suspend_power_down();

            /* Enter MCU stop mode — CPU sleeps here. */
            enter_stop();

            /* --- MCU has woken up --- */

            /* Deep sleep: re-enter stop unless cable/USB woke us. */
            if (deep && wake_source != WAKE_CABLE && wake_source != WAKE_USB) {
                state = SLEEP_STOPPED;
            } else {
                deep  = false;
                state = SLEEP_WAKING;
            }
        } break;

        /* ---------------------------------------------------------- */
        case SLEEP_STOPPED:
            /* Deep sleep re-entry — only cable/USB insertion exits. */
            enter_stop();

            if (wake_source == WAKE_CABLE || wake_source == WAKE_USB) {
                deep  = false;
                state = SLEEP_WAKING;
            }
            /* Otherwise stay in STOPPED, re-enter on next task call. */
            break;

        /* ---------------------------------------------------------- */
        case SLEEP_WAKING: {
            /* Reconnect USB if it was disconnected for sleep. */
            if (wireless_get_current_devs() == DEVS_USB &&
                USB_DRIVER.state == USB_STOP) {
                usb_power_connect();
                restart_usb_driver(&USBD1);
                wireless_devs_change(!DEVS_USB, DEVS_USB, false);
            }

            /* Re-enable QMK subsystems. */
            suspend_wakeup_init();

            /* Clear stale matrix state so ghost keys don't fire. */
            last_matrix_activity_trigger();
            extern matrix_row_t matrix_previous[MATRIX_ROWS];
            memset(matrix_previous, 0, sizeof(matrix_previous));

            /* Board: restore indicators, LEDs, etc. */
            sleep_board_wakeup();

            requested = false;
            state     = SLEEP_AWAKE;
        } break;
    }
}
