// Copyright 2024 Su (@isuua)
// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

/* Transport layer: switches the QMK host driver between USB (ChibiOS)
 * and wireless (UART to module). */

#pragma once

typedef enum {
    TRANSPORT_USB = 1,
    TRANSPORT_WLS,
} transport_t;

void        set_transport(transport_t new_transport);
transport_t get_transport(void);

/* USB power rail control (board provides these via weak override). */
void usb_power_connect(void);
void usb_power_disconnect(void);

/* USB suspend tracking — triggers sleep after prolonged suspend. */
void usb_remote_wakeup(void);
