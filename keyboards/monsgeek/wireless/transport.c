// Copyright 2024 Su (@isuua)
// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "quantum.h"
#include "module.h"
#include "usb_main.h"
#include "transport.h"

#ifndef USB_POWER_DOWN_DELAY
#    define USB_POWER_DOWN_DELAY 10000
#endif

extern host_driver_t chibios_driver;
extern host_driver_t wireless_driver;

static transport_t transport = TRANSPORT_USB;

/* ------------------------------------------------------------------ */
/* USB / wireless driver enable/disable                                 */
/* ------------------------------------------------------------------ */

__attribute__((weak)) void usb_power_connect(void) {}
__attribute__((weak)) void usb_power_disconnect(void) {}

static void wls_transport_enable(bool enable) {
    if (enable) {
        if (host_get_driver() != &wireless_driver)
            host_set_driver(&wireless_driver);
    } else {
        if (*md_getp_state() == MD_STATE_CONNECTED) {
            wireless_driver.send_keyboard(NULL);
            wireless_driver.send_nkro(NULL);
        }
    }
}

static void usb_transport_enable(bool enable) {
    if (enable) {
        if (host_get_driver() != &chibios_driver) {
            extern bool last_suspend_state;
            last_suspend_state = true;
            usb_power_connect();
            restart_usb_driver(&USBD1);
            host_set_driver(&chibios_driver);
        }
    } else {
        if (USB_DRIVER.state == USB_ACTIVE) {
            chibios_driver.send_keyboard(NULL);
            chibios_driver.send_nkro(NULL);
        }
        usbStop(&USBD1);
        usbDisconnectBus(&USBD1);
        usb_power_disconnect();
    }
}

/* ------------------------------------------------------------------ */
/* Transport switching                                                  */
/* ------------------------------------------------------------------ */

void set_transport(transport_t new_transport) {
    if (transport == new_transport) return;
    transport = new_transport;

    switch (transport) {
        case TRANSPORT_USB:
            wls_transport_enable(false);
            usb_transport_enable(true);
            break;
        case TRANSPORT_WLS:
            usb_transport_enable(false);
            wls_transport_enable(true);
            break;
        default:
            break;
    }
}

transport_t get_transport(void) {
    return transport;
}

/* ------------------------------------------------------------------ */
/* USB suspend → sleep trigger                                          */
/* ------------------------------------------------------------------ */

static uint32_t suspend_timer = 0;

void usb_remote_wakeup(void) {
    if (USB_DRIVER.state == USB_SUSPENDED) {
        if (!suspend_timer) suspend_timer = sync_timer_read32();
        if (sync_timer_elapsed32(suspend_timer) >= USB_POWER_DOWN_DELAY) {
            suspend_timer = 0;
            extern void sleep_request(void);
            sleep_request();
        }
    } else {
        suspend_timer = 0;
    }
}
