// Copyright 2024 yangzheng20003 (@yangzheng20003)
// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

/* GPIO pins */
#define USB_POWER_EN_PIN                    B1  /* USB 5V output enable */
#define LED_POWER_EN_PIN                    A5  /* LED strip power MOSFET */
#define LED_BOOST_PIN                       D2  /* LED boost converter enable (off when charging) */
#define BAT_CABLE_PIN                       A7  /* High when USB cable is connected */
#define BAT_FULL_PIN                        A15 /* Low when battery is fully charged */

/* Indicator pool size (max simultaneous blink indicators). */
#define INDICATOR_COUNT                     16  /* max simultaneous blink indicators */
#define FADER_POOL_SIZE                     64  /* max per-LED faders (must fit all overlay LEDs) */

/* Connection indicator LED indices.
 * Mapped to H(USB) J(BT1) K(BT2) L(BT3) ;(BT4) '(BT5) \(2G4) */
#define LED_INDEX_USB                       58
#define LED_INDEX_BT1                       59
#define LED_INDEX_BT2                       60
#define LED_INDEX_BT3                       61
#define LED_INDEX_BT4                       62
#define LED_INDEX_BT5                       63
#define LED_INDEX_2G4                       64

/* Connection indicator colors. */
#define COLOR_BT1                           RGB_CYAN
#define COLOR_BT2                           RGB_CYAN
#define COLOR_BT3                           RGB_CYAN
#define COLOR_BT4                           RGB_CYAN
#define COLOR_BT5                           RGB_CYAN
#define COLOR_2G4                           RGB_GREEN
#define COLOR_USB                           RGB_WHITE

/* Battery */
#define BATTERY_CAPACITY_LOW                15
#define BATTERY_CAPACITY_STOP               0
#define BAT_QUERY_LED_MAP                   {25, 26, 27, 28, 29, 30, 31, 32, 33, 34}

/* Status LED indices */
#define LED_INDEX_CHARGE                    1
#define LED_INDEX_CAPS                      52

/* Indicator fading */
#define INDICATOR_FADE_MS                   200 /* fade duration for all transitions (ms) */
#define INDICATOR_BOARD_DIM                 50  /* effect engine brightness when indicators active (0-255) */

/* Connection indicator blink counts.
 * When a device is selected but not yet connected, the indicator LED blinks
 * this many times.  When the sequence finishes without a connection, the
 * board fades to black and enters low-power sleep.  If the device connects
 * mid-sequence the remaining blinks are cancelled immediately.
 * Pairing mode (long-press) gets a higher count since the user is actively
 * waiting for the host to discover the keyboard. */
#define USB_BLINK_COUNT                     6
#define USB_BLINK_INTERVAL                  500 /* ms between blink toggles */
#define WLS_BLINK_COUNT                     12
#define WLS_BLINK_INTERVAL                  500
#define WLS_PAIR_BLINK_COUNT                48
#define WLS_PAIR_BLINK_INTERVAL             200

/* UART */
#define UART_DRIVER                         SD3
#define UART_TX_PIN                         C10
#define UART_RX_PIN                         C11

/* USB Suspend – controls LED shutdown timing when the host PC suspends.
 * NO_USB_STARTUP_CHECK is defined in wireless.mk when WIRELESS_ENABLE is set,
 *   disabling the blocking while-loop in protocol_pre_task().  This firmware
 *   handles USB suspend non-blockingly via usb_remote_wakeup()
 *   in transport.c, letting the fader and lpwr state machine run normally.
 * USB_SUSPEND_WAKEUP_DELAY: ms to wait after host resume before re-init (QMK default: 200).
 * USB_POWER_DOWN_DELAY:     ms after host suspend signal before LEDs are powered off.
 *   Only used as a safety fallback for actual host suspend — the indicator
 *   fader drives sleep timing for the "USB without cable" case. */
#define USB_SUSPEND_WAKEUP_DELAY            200
#define USB_POWER_DOWN_DELAY                5000

/* Mouse Keys — 3-speed constant mode, no acceleration.
 * Default = slow.  LShift on Fn = custom ramped fast mode
 * that steps through ACL1 → ACL2 over time. */
#define MK_3_SPEED
#define MK_MOMENTARY_ACCEL
#define MK_C_OFFSET_UNMOD   2
#define MK_C_INTERVAL_UNMOD 4
#define MK_C_OFFSET_1       3
#define MK_C_INTERVAL_1     4
#define MK_C_OFFSET_2       6
#define MK_C_INTERVAL_2     4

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

/* Battery query display colors/thresholds. */
#define BAT_QUERY_BRIGHTNESS    150
#define BAT_QUERY_LEVEL1_VAL    50
#define BAT_QUERY_LEVEL1_COLOR  0x00, BAT_QUERY_BRIGHTNESS, 0x00
#define BAT_QUERY_LEVEL2_VAL    30
#define BAT_QUERY_LEVEL2_COLOR  0x00, BAT_QUERY_BRIGHTNESS, 0x00
#define BAT_QUERY_LEVEL3_COLOR  BAT_QUERY_BRIGHTNESS, 0x00, 0x00

/* EEPROM KB datablock layout (eeconfig_*_kb_datablock):
 *   [0 .. 3]   confinfo.raw (devs, last_btdevs, rgb_off)
 *   [4 .. 35]  reserved
 * Total: 36 bytes. */
#define EECONFIG_CONFINFO_USE_SIZE      (4 + 16 + 16)
#define EECONFIG_KB_DATA_SIZE           EECONFIG_CONFINFO_USE_SIZE

#define CONFINFO_DATABLOCK_OFFSET       0
#define CONFINFO_RAW_DATABLOCK_OFFSET   CONFINFO_DATABLOCK_OFFSET
