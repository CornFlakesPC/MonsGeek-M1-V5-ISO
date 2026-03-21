// Copyright 2024 Su (@isuua)
// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

/* Wireless stack — device management, host driver, and main task loop.
 *
 * Key changes from vendor:
 * - wireless_is_connected() provides unified connection state
 * - NKRO packing: first 6 keys in 6KRO report, overflow in NKRO bitmap
 * - No blocking waits anywhere in the send path
 */

#include "quantum.h"
#include "wireless.h"
#include "usb_main.h"

#ifndef WLS_INQUIRY_BAT_TIME
#    define WLS_INQUIRY_BAT_TIME 3000
#endif

/* ------------------------------------------------------------------ */
/* State                                                                */
/* ------------------------------------------------------------------ */

static uint8_t wls_devs = DEVS_USB;

/* Provided by board code (m1_v5_uk.c) */
extern bool charging_state;

/* ------------------------------------------------------------------ */
/* Wireless host driver                                                 */
/* ------------------------------------------------------------------ */

void last_matrix_activity_trigger(void);

static uint8_t wireless_keyboard_leds(void) {
    if (*md_getp_state() == MD_STATE_CONNECTED)
        return *md_getp_indicator();
    return 0;
}

static void wireless_send_keyboard(report_keyboard_t *report) {
    if (*md_getp_state() == MD_STATE_PAIRING) return;

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        wireless_devs_change(wls_devs, wls_devs, false);
        return;
    }

    uint8_t wls_report[MD_SND_CMD_KB_LEN] = {0};
    if (report) memcpy(wls_report, (uint8_t *)report, sizeof(wls_report));
    md_send_kb(wls_report);
}

static void wireless_send_nkro(report_nkro_t *report) {
    static report_keyboard_t temp_kb = {0};
    uint8_t wls_nkro[MD_SND_CMD_NKRO_LEN] = {0};

    if (*md_getp_state() == MD_STATE_PAIRING) return;

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        wireless_devs_change(wls_devs, wls_devs, false);
        return;
    }

    if (report) {
        report_nkro_t temp = *report;
        uint8_t key_count  = 0;

        temp_kb.mods = temp.mods;
        for (uint8_t i = 0; i < NKRO_REPORT_BITS; i++)
            key_count += __builtin_popcount(temp.bits[i]);

        /* Remove keys from temp_kb that are no longer pressed.
         * Must iterate ALL slots — released keys leave zero holes,
         * so we can't stop at the first zero. */
        for (uint8_t i = 0; i < KEYBOARD_REPORT_KEYS; i++) {
            if (temp_kb.keys[i] == 0) continue;

            report_nkro_t scan = *report;
            bool found         = false;

            for (uint8_t c = 0; c < key_count; c++) {
                uint8_t n;
                for (n = 0; n < NKRO_REPORT_BITS && !scan.bits[n]; n++) {}
                if (n >= NKRO_REPORT_BITS) break;
                uint8_t usageid = (n << 3) | biton(scan.bits[n]);
                del_key_bit(&scan, usageid);
                if (usageid == temp_kb.keys[i]) { found = true; break; }
            }
            if (!found) temp_kb.keys[i] = 0;
        }

        /* Pack keys: first 6 into the keyboard report, overflow into NKRO bitmap.
         * This works around the wireless module not having an NKRO protocol flag. */
        temp = *report;
        for (uint8_t i = 0; i < key_count; i++) {
            uint8_t n;
            for (n = 0; n < NKRO_REPORT_BITS && !temp.bits[n]; n++) {}
            if (n >= NKRO_REPORT_BITS) break;
            uint8_t usageid = (n << 3) | biton(temp.bits[n]);
            del_key_bit(&temp, usageid);

            /* Try to fit in the 6KRO report. */
            uint8_t idx;
            for (idx = 0; idx < KEYBOARD_REPORT_KEYS; idx++) {
                if (temp_kb.keys[idx] == usageid) break;
                if (temp_kb.keys[idx] == 0) { temp_kb.keys[idx] = usageid; break; }
            }

            /* Overflow goes into the NKRO bitmap. */
            if (idx == KEYBOARD_REPORT_KEYS && usageid < (MD_SND_CMD_NKRO_LEN * 8)) {
                wls_nkro[usageid / 8] |= 1 << (usageid % 8);
            }
        }
    } else {
        memset(&temp_kb, 0, sizeof(temp_kb));
    }

    /* Send both reports: 6KRO first, then NKRO overflow.
     * Wait for the first to be queued before sending the second. */
    while (smsg_is_busy()) md_main_task();
    host_keyboard_send(&temp_kb);
    md_send_nkro(wls_nkro);
}

static void wireless_send_mouse(report_mouse_t *report) {
    if (*md_getp_state() == MD_STATE_PAIRING) return;

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        wireless_devs_change(wls_devs, wls_devs, false);
        return;
    }

    typedef struct {
        uint8_t buttons;
        int8_t  x;
        int8_t  y;
        int8_t  z;
        int8_t  h;
    } __attribute__((packed)) wls_mouse_t;

    wls_mouse_t wls_mouse = {0};
    if (report) {
        wls_mouse.buttons = report->buttons;
        wls_mouse.x       = report->x;
        wls_mouse.y       = report->y;
        wls_mouse.z       = report->h;
        wls_mouse.h       = report->v;
    }
    md_send_mouse((uint8_t *)&wls_mouse);
}

static void wireless_send_extra(report_extra_t *report) {
    if (*md_getp_state() == MD_STATE_PAIRING) return;

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        wireless_devs_change(wls_devs, wls_devs, false);
        return;
    }

    if (report) {
        uint16_t usage = report->usage;
        switch (usage) {
            case 0x81: case 0x82: case 0x83:
                usage = 1 << (usage - 0x81);
                md_send_system((uint8_t *)&usage);
                break;
            default:
                md_send_consumer((uint8_t *)&usage);
                break;
        }
    }
}

#ifdef RAW_ENABLE
void wireless_send_raw_hid(uint8_t *data, uint8_t length);
#endif

host_driver_t wireless_driver = {
    .keyboard_leds = wireless_keyboard_leds,
    .send_keyboard = wireless_send_keyboard,
    .send_nkro     = wireless_send_nkro,
    .send_mouse    = wireless_send_mouse,
    .send_extra    = wireless_send_extra,
#ifdef RAW_ENABLE
    .send_raw_hid  = wireless_send_raw_hid,
#endif
};

/* ------------------------------------------------------------------ */
/* Device management                                                    */
/* ------------------------------------------------------------------ */

__attribute__((weak)) void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset) {}

void wireless_devs_change(uint8_t old_devs, uint8_t new_devs, bool reset) {
    bool crossing = (old_devs == DEVS_USB) != (new_devs == DEVS_USB);

    if (crossing)
        set_transport((new_devs != DEVS_USB) ? TRANSPORT_WLS : TRANSPORT_USB);

    bool changed = (wls_devs != new_devs) || reset;

    if (changed) {
        *md_getp_state()     = MD_STATE_DISCONNECTED;
        *md_getp_indicator() = 0;
    }

    wls_devs = new_devs;
    last_matrix_activity_trigger();

    /* Skip redundant module command and board callback when nothing
     * actually changed (e.g. suspend_wakeup_init re-setting the
     * same device).  Transport reinit above still runs if needed. */
    if (changed || crossing) {
        md_devs_change(new_devs, reset);
        wireless_devs_change_kb(old_devs, new_devs, reset);
    }
}

uint8_t wireless_get_current_devs(void) {
    return wls_devs;
}

/* ------------------------------------------------------------------ */
/* Connection state                                                     */
/* ------------------------------------------------------------------ */

bool wireless_is_connected(void) {
    if (wls_devs == DEVS_USB)
        return charging_state && USB_DRIVER.state == USB_ACTIVE;
    return *md_getp_state() == MD_STATE_CONNECTED;
}

/* ------------------------------------------------------------------ */
/* Init                                                                 */
/* ------------------------------------------------------------------ */

void wireless_init(void) {
    md_init();
}

/* ------------------------------------------------------------------ */
/* Board post-task callback (weak default)                              */
/* ------------------------------------------------------------------ */

__attribute__((weak)) void wireless_post_task(void) {}

/* ------------------------------------------------------------------ */
/* Main task                                                            */
/* ------------------------------------------------------------------ */

void wireless_task(void) {
    /* Sleep state machine always runs (handles all sleep states). */
    sleep_task();

    /* Module UART protocol — send queued packets, receive responses. */
    md_main_task();

    /* Board-specific per-frame work (activity tracking, etc.).
     * Skip during sleep to avoid spurious state changes. */
    if (sleep_get_state() == SLEEP_AWAKE)
        wireless_post_task();

    /* USB suspend tracking (triggers sleep after prolonged suspend). */
    if (get_transport() == TRANSPORT_USB) {
        usb_remote_wakeup();
    }
    /* Battery polling (wireless mode, not sleeping). */
    else if (sleep_get_state() == SLEEP_AWAKE) {
        static uint32_t bat_timer = 0;
        if (sync_timer_elapsed32(bat_timer) >= WLS_INQUIRY_BAT_TIME) {
            if (md_inquire_bat())
                bat_timer = sync_timer_read32();
        }
    }
}

/* ------------------------------------------------------------------ */
/* QMK integration — housekeeping_task_kb                               */
/* ------------------------------------------------------------------ */

void housekeeping_task_kb(void) {
    /* Transport lock: only run sleep task so the board can still
     * enter/exit sleep.  Skip all wireless protocol work. */
    extern bool kb_locked;
    if (kb_locked) {
        sleep_task();
        return;
    }

    wireless_task();
}
