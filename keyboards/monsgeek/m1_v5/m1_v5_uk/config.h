// Copyright 2024 yangzheng20003 (@yangzheng20003)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#define USB_POWER_EN_PIN                    B1 // USB ENABLE pin
#define LED_POWER_EN_PIN                    A5 // LED ENABLE pin
#define HS_BAT_CABLE_PIN                    A7 // USB insertion detection pin
#define HS_LED_BOOSTING_PIN                 D2 // LED BOOSTING

#define BAT_FULL_PIN                        A15
#define BAT_FULL_STATE                      1

#define HS_RGB_INDICATOR_COUNT              99
#define HS_RGB_BAT_COUNT                    1


/* Device Connection RGB Indicator Light Index And Color
 * Mapped to Q(BT1) W(BT2) E(BT3) R(BT4) T(BT5) Y(2G4) U(USB) */
#define HS_RGB_BLINK_INDEX_BT1              50
#define HS_RGB_BLINK_INDEX_BT2              49
#define HS_RGB_BLINK_INDEX_BT3              48
#define HS_RGB_BLINK_INDEX_BT4              47
#define HS_RGB_BLINK_INDEX_BT5              46
#define HS_RGB_BLINK_INDEX_2G4              45
#define HS_RGB_BLINK_INDEX_WIN              80
#define HS_RGB_BLINK_INDEX_MAC              81
#define HS_RGB_BLINK_INDEX_USB              44

#define HS_LBACK_COLOR_BT1                  RGB_CYAN
#define HS_LBACK_COLOR_BT2                  RGB_CYAN
#define HS_LBACK_COLOR_BT3                  RGB_CYAN
#define HS_LBACK_COLOR_BT4                  RGB_CYAN
#define HS_LBACK_COLOR_BT5                  RGB_CYAN
#define HS_LBACK_COLOR_2G4                  RGB_GREEN
#define HS_LBACK_COLOR_USB                  RGB_WHITE

#define HS_PAIR_COLOR_BT1                   RGB_CYAN
#define HS_PAIR_COLOR_BT2                   RGB_CYAN
#define HS_PAIR_COLOR_BT3                   RGB_CYAN
#define HS_PAIR_COLOR_BT4                   RGB_CYAN
#define HS_PAIR_COLOR_BT5                   RGB_CYAN
#define HS_PAIR_COLOR_2G4                   RGB_GREEN
#define HS_PAIR_COLOR_USB                   RGB_WHITE

/* Battery */
#define BATTERY_CAPACITY_LOW                15
#define BATTERY_CAPACITY_STOP               0
#define RGB_MATRIX_BAT_INDEX_MAP            {25, 26, 27, 28, 29, 30, 31, 32, 33, 34}

/* Status Indicator Lamp */
#define HS_MATRIX_BLINK_INDEX_BAT           1
#define HS_RGB_INDEX_CAPS                   52
#define HS_RGB_INDEX_WIN_LOCK               80

#define SYSTEM_WIN_PIN                      C15
#define SYSTEM_MAC_PIN                      C14

/* UART */
#define UART_DRIVER                         SD3
#define UART_TX_PIN                         C10
#define UART_RX_PIN                         C11

/* USB Suspend – controls LED shutdown timing when the host PC suspends.
 * NO_USB_STARTUP_CHECK is defined in wireless.mk when WIRELESS_ENABLE is set,
 *   disabling the blocking while-loop in protocol_pre_task().  This firmware
 *   handles USB suspend non-blockingly via usb_remote_wakeup() / usb_remote_host()
 *   in transport.c, letting the fader and lpwr state machine run normally.
 * USB_SUSPEND_WAKEUP_DELAY: ms to wait after host resume before re-init (QMK default: 200).
 * USB_POWER_DOWN_DELAY:     ms after host suspend signal before LEDs are powered off.
 *   Only used as a safety fallback for actual host suspend — the indicator
 *   fader drives sleep timing for the "USB without cable" case. */
#define USB_SUSPEND_WAKEUP_DELAY            200
#define USB_POWER_DOWN_DELAY                5000

/* Connection indicator blink counts.
 * When a device is selected but not yet connected, the indicator LED blinks
 * this many times.  When the sequence finishes without a connection, the
 * board fades to black and enters low-power sleep.  If the device connects
 * mid-sequence the remaining blinks are cancelled immediately.
 * Pairing mode (long-press) gets a higher count since the user is actively
 * waiting for the host to discover the keyboard. */
#define HS_USB_BLINK_COUNT                  6
#define HS_WLS_BLINK_COUNT                  12
#define HS_WLS_PAIR_BLINK_COUNT             75

/* Encoder */
#define ENCODER_MAP_KEY_DELAY               1

/* SPI */
#define SPI_DRIVER                          SPIDQ
#define SPI_SCK_PIN                         B3
#define SPI_MOSI_PIN                        B5
#define SPI_MISO_PIN                        B4

/* Flash */
#define EXTERNAL_FLASH_SPI_SLAVE_SELECT_PIN C12
#define WEAR_LEVELING_LOGICAL_SIZE          (WEAR_LEVELING_BACKING_SIZE / 2)

/* RGB Matrix */
#define RGB_MATRIX_FRAMEBUFFER_EFFECTS
#define RGB_MATRIX_KEYPRESSES

/* WS2812 */
#define WS2812_SPI_DRIVER  SPIDM2
#define WS2812_SPI_DIVISOR 32

#define RGB_MATRIX_BAT_VAL      150
#define IM_BAT_REQ_LEVEL1_VAL   50
#define IM_BAT_REQ_LEVEL1_COLOR 0x00, RGB_MATRIX_BAT_VAL, 0x00
#define IM_BAT_REQ_LEVEL2_VAL   30
#define IM_BAT_REQ_LEVEL2_COLOR 0x00, RGB_MATRIX_BAT_VAL, 0x00
#define IM_BAT_REQ_LEVEL3_COLOR RGB_MATRIX_BAT_VAL, 0x00, 0x00

/* rgb_record */
#define ENABLE_RGB_MATRIX_RGBR_PLAY
#define RGBREC_CHANNEL_NUM         4
/* EEPROM KB datablock layout (eeconfig_*_kb_datablock):
 *   [0 .. RGBREC-1]            rgbrec channel data (720 bytes)
 *   [CONFINFO + 0 .. +3]       confinfo.raw (devs, last_btdevs)
 *   [CONFINFO + 4]             sat_index
 *   [CONFINFO + 5]             hue_index
 *   [CONFINFO + 6]             rgb_mode_before_off
 *   [CONFINFO + 7 .. +35]      reserved
 * Total: 720 + 36 = 756 bytes. */
#define EECONFIG_CONFINFO_USE_SIZE  (4 + 16 + 16)
#define EECONFIG_RGBREC_USE_SIZE    (RGBREC_CHANNEL_NUM * MATRIX_ROWS * MATRIX_COLS * 2)
#define EECONFIG_KB_DATA_SIZE       (EECONFIG_RGBREC_USE_SIZE + EECONFIG_CONFINFO_USE_SIZE)

/* KB datablock offsets */
#define RGBREC_DATABLOCK_OFFSET     0
#define CONFINFO_DATABLOCK_OFFSET   EECONFIG_RGBREC_USE_SIZE
#define CONFINFO_RAW_DATABLOCK_OFFSET CONFINFO_DATABLOCK_OFFSET
#define SAT_INDEX_DATABLOCK_OFFSET  (CONFINFO_DATABLOCK_OFFSET + 4)
#define HUE_INDEX_DATABLOCK_OFFSET  (CONFINFO_DATABLOCK_OFFSET + 5)
