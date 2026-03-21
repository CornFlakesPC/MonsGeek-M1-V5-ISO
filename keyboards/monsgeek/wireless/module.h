// Copyright 2024 Su (@isuua)
// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

/* UART protocol definitions for the external BT/2.4G wireless module.
 * The on-wire format is: [command] [payload...] [checksum].
 * Checksum is the sum of all preceding bytes (mod 256). */

#pragma once

/* ------------------------------------------------------------------ */
/* Device indices                                                       */
/* ------------------------------------------------------------------ */

enum {
    DEVS_USB = 0,
    DEVS_BT1,
    DEVS_BT2,
    DEVS_BT3,
    DEVS_BT4,
    DEVS_BT5,
    DEVS_2G4,
};

/* ------------------------------------------------------------------ */
/* Module connection state (reported by the module via UART)            */
/* ------------------------------------------------------------------ */

enum {
    MD_STATE_NONE = 0,
    MD_STATE_PAIRING,
    MD_STATE_CONNECTED,
    MD_STATE_DISCONNECTED,
    MD_STATE_REJECT,
};

/* ------------------------------------------------------------------ */
/* Send command payload lengths                                         */
/* ------------------------------------------------------------------ */

enum {
    MD_SND_CMD_KB_LEN           = 8,
    MD_SND_CMD_NKRO_LEN         = 14,
    MD_SND_CMD_CONSUMER_LEN     = 2,
    MD_SND_CMD_SYSTEM_LEN       = 1,
    MD_SND_CMD_FN_LEN           = 1,
    MD_SND_CMD_MOUSE_LEN        = 5,
    MD_SND_CMD_DEVINFO_LEN      = 18,
    MD_SND_CMD_MANUFACTURER_LEN = 46,
    MD_SND_CMD_PRODUCT_LEN      = 46,
};

/* ------------------------------------------------------------------ */
/* Send commands (MCU → module)                                         */
/* ------------------------------------------------------------------ */

enum {
    /* HID reports */
    MD_SND_CMD_SEND_KB       = 0xA1,
    MD_SND_CMD_SEND_NKRO     = 0xA2,
    MD_SND_CMD_SEND_CONSUMER = 0xA3,
    MD_SND_CMD_SEND_SYSTEM   = 0xA4,
    MD_SND_CMD_SEND_FN       = 0xA5,
    MD_SND_CMD_SEND_MOUSE    = 0xA8,
    MD_SND_CMD_SEND_DEVINFO  = 0xA9,

    /* Dongle configuration */
    MD_SND_CMD_MANUFACTURER = 0xAB,
    MD_SND_CMD_PRODUCT      = 0xAC,
    MD_SND_CMD_VPID         = 0xAD,

    /* RAW HID (VIA) */
    MD_SND_CMD_RAW    = 0xAF,
    MD_SND_CMD_RAW_IN = 0x61,

    /* Device control */
    MD_SND_CMD_DEVCTRL                    = 0xA6,
    MD_SND_CMD_DEVCTRL_BAT                = 0xA7,
    MD_SND_CMD_DEVCTRL_USB                = 0x11,
    MD_SND_CMD_DEVCTRL_2G4                = 0x30,
    MD_SND_CMD_DEVCTRL_BT1                = 0x31,
    MD_SND_CMD_DEVCTRL_BT2                = 0x32,
    MD_SND_CMD_DEVCTRL_BT3                = 0x33,
    MD_SND_CMD_DEVCTRL_BT4                = 0x34,
    MD_SND_CMD_DEVCTRL_BT5                = 0x35,
    MD_SND_CMD_DEVCTRL_PAIR               = 0x51,
    MD_SND_CMD_DEVCTRL_CLEAN              = 0x52, /* clear pairing data */
    MD_SND_CMD_DEVCTRL_INQVOL             = 0x53, /* query battery level */
    MD_SND_CMD_DEVCTRL_SLEEP_BT_EN        = 0x55, /* enable 30min sleep in BT mode */
    MD_SND_CMD_DEVCTRL_SLEEP_BT_DIS       = 0x56, /* disable 30min sleep in BT mode */
    MD_SND_CMD_DEVCTRL_SLEEP_2G4_EN       = 0x57, /* enable 30min sleep in 2.4G mode */
    MD_SND_CMD_DEVCTRL_SLEEP_2G4_DIS      = 0x58, /* disable 30min sleep in 2.4G mode */
    MD_SND_CMD_DEVCTRL_FORCED_PAIRING_BT  = 0x62, /* factory BT pairing */
    MD_SND_CMD_DEVCTRL_FORCED_PAIRING_2G4 = 0x63, /* factory 2.4G pairing */
    MD_SND_CMD_DEVCTRL_CHARGING           = 0x64, /* battery charging active */
    MD_SND_CMD_DEVCTRL_CHARGING_STOP      = 0x65, /* battery charging stopped */
    MD_SND_CMD_DEVCTRL_CHARGING_DONE      = 0x66, /* battery charging complete */
    MD_SND_CMD_DEVCTRL_FW_VERSION         = 0x70, /* query module firmware version */
    MD_SND_CMD_INVALID_DATA               = 0x00,
};

/* ------------------------------------------------------------------ */
/* Receive commands (module → MCU)                                      */
/* ------------------------------------------------------------------ */

enum {
    MD_REV_CMD_RAW                  = 0xAF,
    MD_REV_CMD_RAW_OUT              = 0x60,
    MD_REV_CMD_INDICATOR            = 0x5A,
    MD_REV_CMD_DEVCTRL              = 0x5B,
    MD_REV_CMD_DEVCTRL_PAIRING      = 0x31,
    MD_REV_CMD_DEVCTRL_CONNECTED    = 0x32,
    MD_REV_CMD_DEVCTRL_DISCONNECTED = 0x33,
    MD_REV_CMD_DEVCTRL_REJECT       = 0x36,
    MD_REV_CMD_BATVOL               = 0x5C,
    MD_REV_CMD_MD_FW_VERSION        = 0x5D,
    MD_REV_CMD_HOST_STATE           = 0x60,
    MD_REV_CMD_HOST_STATE_SUSPEND   = 0x00,
    MD_REV_CMD_HOST_STATE_RESUME    = 0x01,
};

/* ------------------------------------------------------------------ */
/* Functions                                                            */
/* ------------------------------------------------------------------ */

void     md_init(void);
void     md_main_task(void);

/* HID report sends (queued via smsg) */
void     md_send_kb(uint8_t *data);
void     md_send_nkro(uint8_t *data);
void     md_send_consumer(uint8_t *data);
void     md_send_system(uint8_t *data);
void     md_send_mouse(uint8_t *data);

/* Device control */
void     md_send_devctrl(uint8_t cmd);
void     md_send_devctrl_bat(uint8_t cmd);
void     md_devs_change(uint8_t devs, bool reset);
bool     md_inquire_bat(void);

/* Dongle / device info */
void     md_send_devinfo(const char *name);
void     md_send_manufacturer(char *str, uint8_t len);
void     md_send_product(char *str, uint8_t len);
void     md_send_vpid(uint16_t vid, uint16_t pid);

/* RAW HID (VIA) */
void     md_send_raw(uint8_t *data, uint8_t length);

/* Low-level packet send */
void     md_send_pkt(uint8_t *data, uint32_t len);

/* State accessors */
uint8_t  md_get_version(void);
uint8_t *md_getp_state(void);
uint8_t *md_getp_bat(void);
uint8_t *md_getp_indicator(void);

/* Receive callbacks (weak, override in board code) */
bool     md_receive_process_user(uint8_t *pdata, uint8_t len);
void     md_receive_raw_cb(uint8_t *pdata, uint8_t len);
void     md_receive_host_cb(bool resume);
