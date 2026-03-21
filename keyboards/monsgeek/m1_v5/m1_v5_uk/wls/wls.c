// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "wls.h"

static ioline_t col_pins[MATRIX_COLS] = MATRIX_COL_PINS;

static uint32_t wls_activity_timer = 0x00;

void wls_activity_set_timer(uint32_t time) {
    wls_activity_timer = time;
}

uint32_t wls_activity_get_timer(void) {
    return wls_activity_timer;
}

bool wls_activity_hook(void) {
    static uint8_t last_status;

    if (last_status != *md_getp_state()) {
        last_status = *md_getp_state();
        wls_activity_set_timer(0x00);
    }

    switch (*md_getp_state()) {
        case MD_STATE_NONE: {
            wls_activity_set_timer(0x00);
        } break;

        case MD_STATE_DISCONNECTED:
            if (wls_activity_get_timer() == 0x00) {
                wls_activity_set_timer(timer_read32());
                /* Only trigger the indicator if one isn't already running.
                 * wireless_devs_change() already calls wireless_devs_change_kb()
                 * which sets up the indicator — calling it again here would
                 * restart the blink sequence and reset the phase.  But for
                 * asynchronous disconnects (module reports via UART) we do
                 * need to start the indicator here. */
                if (!indicators_any_blink_active()) {
                    extern void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset);
                    wireless_devs_change_kb(wireless_get_current_devs(), wireless_get_current_devs(), false);
                }
            } else {
                if (timer_elapsed32(wls_activity_get_timer()) >= WLS_DISCONNECT_TIMEOUT) {
                    wls_activity_set_timer(timer_read32());
                    md_send_devctrl(MD_SND_CMD_DEVCTRL_USB);
                    wait_ms(200);
                    lpwr_set_timeout_manual(true);
                }
            }
            /* fallthrough */
        case MD_STATE_CONNECTED:
            if (wls_activity_get_timer() == 0x00) {
                wls_activity_set_timer(timer_read32());
            } else {
                if (timer_elapsed32(wls_activity_get_timer()) >= WLS_IDLE_TIMEOUT) {
                    wls_activity_set_timer(timer_read32());
                    lpwr_set_timeout_manual(true);
                }
            }
        default:
            break;
    }
    return true;
}

void lpwr_exti_init_hook(void) {
    if (lower_sleep) {
#if DIODE_DIRECTION == ROW2COL
        for (uint8_t i = 0; i < ARRAY_SIZE(col_pins); i++) {
            if (col_pins[i] != NO_PIN) {
                setPinOutput(col_pins[i]);
                writePinHigh(col_pins[i]);
            }
        }
#endif
    }
    setPinInput(BAT_CABLE_PIN);
    waitInputPinDelay();
    palEnableLineEvent(BAT_CABLE_PIN, PAL_EVENT_MODE_RISING_EDGE);
}

void palcallback_cb(uint8_t line) {
    switch (line) {
        case PAL_PAD(BAT_CABLE_PIN): {
            lpwr_set_sleep_wakeupcd(LPWR_WAKEUP_CABLE);
        } break;
        default:
            break;
    }
}

void lpwr_stop_hook_pre(void) {
    gpio_write_pin_low(LED_POWER_EN_PIN);
    gpio_write_pin_low(A9);
    gpio_write_pin_low(LED_BOOST_PIN);

    if (lower_sleep) {
        md_send_devctrl(MD_SND_CMD_DEVCTRL_USB);
        wait_ms(200);
        lpwr_set_sleep_wakeupcd(LPWR_WAKEUP_UART);
    }
}

void lpwr_stop_hook_post(void) {
    if (lower_sleep) {
        switch (lpwr_get_sleep_wakeupcd()) {
            case LPWR_WAKEUP_USB:
            case LPWR_WAKEUP_CABLE: {
                lower_sleep = false;
                lpwr_set_state(LPWR_WAKEUP);
            } break;
            default: {
                lpwr_set_state(LPWR_STOP);
            } break;
        }
    }
}
