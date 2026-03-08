// Copyright 2024 yangzheng20003 (@yangzheng20003)
// SPDX-License-Identifier: GPL-2.0-or-later

#include QMK_KEYBOARD_H
#include "eeconfig.h"
#include "m1_v5_uk.h"

#ifdef WIRELESS_ENABLE
#    include "rgb_record/rgb_record.h"
#    include "wls/wls.h"
#    include "wireless.h"
#    include "usb_main.h"
#    include "lowpower.h"
#endif

typedef union {
    uint32_t raw;
    struct {
        uint8_t devs : 3;
        uint8_t last_btdevs : 3;
        uint8_t rgb_off : 1;
    };
} confinfo_t;
confinfo_t confinfo;

typedef struct {
    bool active;
    uint32_t timer;
    uint32_t interval;
    uint32_t times;
    uint8_t index;
    RGB rgb;
    uint8_t current_val;   // fader: current brightness 0-255
    void (*blink_cb)(uint8_t);
} hs_rgb_indicator_t;

/* Full fade (0→255) duration in milliseconds. */
#define INDICATOR_FADE_MS     200
/* Board brightness fraction when indicators are active (0-255 scale). */
#define INDICATOR_BOARD_DIM   50

hs_rgb_indicator_t hs_rgb_indicators[HS_RGB_INDICATOR_COUNT];
hs_rgb_indicator_t hs_rgb_bat[HS_RGB_BAT_COUNT];

/* Board dimming state — only the frame callback touches LEDs. */
static uint8_t  board_base_val    = 0;   // user's real brightness (from EEPROM)
static uint8_t  board_dim_current = 255; // fader: 255 = no dimming
static uint32_t fade_last_time    = 0;   // timestamp for time-based fading

// Weak function declaration for user override
__attribute__((weak)) bool hs_reset_settings_user(void);

uint32_t post_init_timer       = 0x00;
bool     wireless_ready        = false;
bool     inqbat_flag           = false;
bool     mac_status            = false;
bool     charging_state        = false;
bool     bat_full_flag         = false;
bool     enable_bat_indicators = true;
uint32_t bat_indicator_cnt     = 0;
bool     test_white_light_flag = false;
bool     im_test_rate_flag     = false;
bool     lower_sleep           = false;
bool     rk_bat_req_flag       = false;
uint8_t  buff[]                = {14, 8, 2, 1, 1, 1, 1, 1, 1, 1, 0};

static uint32_t ee_clr_timer = 0;

void eeconfig_confinfo_update(uint32_t raw) {
    eeconfig_update_kb_datablock(&raw, CONFINFO_RAW_DATABLOCK_OFFSET, sizeof(raw));
}

uint32_t eeconfig_confinfo_read(void) {
    uint32_t raw = 0;
    eeconfig_read_kb_datablock(&raw, CONFINFO_RAW_DATABLOCK_OFFSET, sizeof(raw));
    return raw;
}

void eeconfig_confinfo_default(void) {
    confinfo.devs        = 0; // DEVS_USB
    confinfo.last_btdevs = 1;
    eeconfig_confinfo_update(confinfo.raw);

#ifdef WIRELESS_ENABLE
    /* Sync EEPROM hue/sat indices with the defaults from keyboard.json
     * so that HUE+/HUE- cycling starts from the correct position after EE_CLR */
    {
        uint8_t hue_idx = find_hue_index(RGB_MATRIX_DEFAULT_HUE);
        uint8_t sat_idx = find_sat_index(hue_idx, RGB_MATRIX_DEFAULT_SAT);
        eeconfig_update_kb_datablock(&sat_idx, SAT_INDEX_DATABLOCK_OFFSET, 1);
        eeconfig_update_kb_datablock(&hue_idx, HUE_INDEX_DATABLOCK_OFFSET, 1);
    }
#endif

#ifdef RGBLIGHT_ENABLE
    rgblight_mode(buff[0]);
#endif
}

void eeconfig_confinfo_init(void) {
    confinfo.raw = eeconfig_confinfo_read();
    /* Treat zero (BSS default) and out-of-range values (e.g. 0xFFFFFFFF from
     * erased EEPROM or a previous firmware) as uninitialized. Without this,
     * stale data can set confinfo.devs to a wireless mode, causing the init
     * code to kill USB before the host finishes enumeration. */
    if (!confinfo.raw || confinfo.devs > 6 || confinfo.last_btdevs > 5) {
        confinfo.raw = 0;
        eeconfig_confinfo_default();
    }
}

void keyboard_post_init_kb(void) {
#ifdef CONSOLE_ENABLE
    debug_enable = true;
#endif

    eeconfig_confinfo_init();

    /* Capture the user's EEPROM brightness as the baseline for the
     * frame callback's dimming logic. */
    board_base_val = rgb_matrix_get_hsv().v;

    /* Restore RGB off state immediately so LEDs don't flash on boot.
     * The frame callback will maintain val=0 going forward. */
    if (confinfo.rgb_off) {
        HSV hsv = rgb_matrix_get_hsv();
        rgb_matrix_sethsv_noeeprom(hsv.h, hsv.s, 0);
    }

#ifdef LED_POWER_EN_PIN
    gpio_set_pin_output(LED_POWER_EN_PIN);
    gpio_write_pin_high(LED_POWER_EN_PIN);

    gpio_set_pin_output(HS_LED_BOOSTING_PIN);
    gpio_write_pin_high(HS_LED_BOOSTING_PIN);
#endif

#ifdef MM_BT_DEF_PIN
    setPinInputHigh(MM_BT_DEF_PIN);
#endif

#ifdef MM_2G4_DEF_PIN
    setPinInputHigh(MM_2G4_DEF_PIN);
#endif

#ifdef USB_POWER_EN_PIN
    gpio_write_pin_low(USB_POWER_EN_PIN);
    gpio_set_pin_output(USB_POWER_EN_PIN);
#endif

#ifdef HS_BAT_CABLE_PIN
    setPinInput(HS_BAT_CABLE_PIN);
#endif

#ifdef BAT_FULL_PIN
    setPinInputHigh(BAT_FULL_PIN);
#endif

#ifdef WIRELESS_ENABLE
    wireless_init();
    wireless_ready = true;
    /* If USB cable is physically connected at boot, force USB mode regardless
     * of the stored wireless device setting. This prevents stale EEPROM data
     * (or a previous wireless session) from killing USB during enumeration. */
    if (readPin(HS_BAT_CABLE_PIN)) {
        confinfo.devs = DEVS_USB;
    }
#    if (!(defined(HS_BT_DEF_PIN) && defined(HS_2G4_DEF_PIN)))
    wireless_devs_change(!confinfo.devs, confinfo.devs, false);
#    endif
    post_init_timer = timer_read32();
#endif

    keyboard_post_init_user();
}

#ifdef WIRELESS_ENABLE

void usb_power_connect(void) {
#    ifdef USB_POWER_EN_PIN
    gpio_write_pin_low(USB_POWER_EN_PIN);
#    endif
}

void usb_power_disconnect(void) {
#    ifdef USB_POWER_EN_PIN
    gpio_write_pin_high(USB_POWER_EN_PIN);
#    endif
}

void suspend_power_down_kb(void) {
#    ifdef LED_POWER_EN_PIN
    gpio_write_pin_low(LED_POWER_EN_PIN);
#    endif
    /* Disable LED boost converter during suspend to cut standby power draw.
     * USB_POWER_DOWN_DELAY (config.h) controls how quickly we enter this
     * state after the host signals suspend (default was 10 s, set to 2 s). */
    gpio_write_pin_low(HS_LED_BOOSTING_PIN);

    suspend_power_down_user();
}

void suspend_wakeup_init_kb(void) {
    /* Re-enable LED boost converter so the RGB matrix lights up on wake. */
    gpio_write_pin_high(HS_LED_BOOSTING_PIN);
#    ifdef LED_POWER_EN_PIN
    gpio_write_pin_high(LED_POWER_EN_PIN);
#    endif

    wireless_devs_change(wireless_get_current_devs(), wireless_get_current_devs(), false);
    suspend_wakeup_init_user();
    hs_rgb_blink_set_timer(timer_read32());
}

bool lpwr_is_allow_timeout_hook(void) {
    if (wireless_get_current_devs() == DEVS_USB) {
        return (USB_DRIVER.state == USB_SUSPENDED);
    }

    return true;
}

void wireless_post_task(void) {
    // Auto-switch device after init
    if (post_init_timer && timer_elapsed32(post_init_timer) >= 100) {
        md_send_devctrl(MD_SND_CMD_DEVCTRL_FW_VERSION);   // get the module fw version.
        md_send_devctrl(MD_SND_CMD_DEVCTRL_SLEEP_BT_EN);  // timeout 30min to sleep in bt mode, enable
        md_send_devctrl(MD_SND_CMD_DEVCTRL_SLEEP_2G4_EN); // timeout 30min to sleep in 2.4g mode, enable
        wireless_devs_change(!confinfo.devs, confinfo.devs, false);
        post_init_timer = 0x00;
    }

    hs_mode_scan(false, confinfo.devs, confinfo.last_btdevs);

    uint8_t hs_now_mode;
    static uint32_t hs_current_time;

    charging_state = readPin(HS_BAT_CABLE_PIN);

    bat_full_flag = readPin(BAT_FULL_PIN);

    if (charging_state && (bat_full_flag)) {
        hs_now_mode = MD_SND_CMD_DEVCTRL_CHARGING_DONE;
    } else if (charging_state) {
        hs_now_mode = MD_SND_CMD_DEVCTRL_CHARGING;
    } else {
        hs_now_mode = MD_SND_CMD_DEVCTRL_CHARGING_STOP;
    }

    if (!hs_current_time || timer_elapsed32(hs_current_time) > 1000) {
        hs_current_time = timer_read32();
        md_send_devctrl(hs_now_mode);
        md_send_devctrl(MD_SND_CMD_DEVCTRL_INQVOL);
    }

    if (charging_state) {
        writePin(HS_LED_BOOSTING_PIN, 0);
    } else {
        writePin(HS_LED_BOOSTING_PIN, 1);
    }

}

uint32_t wls_process_long_press(uint32_t trigger_time, void *cb_arg) {
    uint16_t keycode = *((uint16_t *)cb_arg);

    switch (keycode) {
        case KC_BT1: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                wireless_devs_change(wireless_get_current_devs(), DEVS_BT1, true);
            }

        } break;
        case KC_BT2: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                wireless_devs_change(wireless_get_current_devs(), DEVS_BT2, true);
            }
        } break;
        case KC_BT3: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                wireless_devs_change(wireless_get_current_devs(), DEVS_BT3, true);
            }
        } break;
        case KC_2G4: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_2g4) || (mode == hs_wireless) || (mode == hs_none)) {
                wireless_devs_change(wireless_get_current_devs(), DEVS_2G4, true);
            }
        } break;
        case EE_CLR:
            break;
        default:
            break;
    }

    return 0;
}

bool process_record_wls(uint16_t keycode, keyrecord_t *record) {
    static uint16_t keycode_shadow                     = 0x00;
    static deferred_token wls_process_long_press_token = INVALID_DEFERRED_TOKEN;

    keycode_shadow = keycode;

#    ifndef WLS_KEYCODE_PAIR_TIME
#        define WLS_KEYCODE_PAIR_TIME 3000
#    endif

#    define WLS_KEYCODE_EXEC(wls_dev)                                                                                          \
        do {                                                                                                                   \
            if (record->event.pressed) {                                                                                       \
                if (wireless_get_current_devs() != wls_dev)                                                                    \
                    wireless_devs_change(wireless_get_current_devs(), wls_dev, false);                                         \
                if (wls_process_long_press_token == INVALID_DEFERRED_TOKEN) {                                                  \
                    wls_process_long_press_token = defer_exec(WLS_KEYCODE_PAIR_TIME, wls_process_long_press, &keycode_shadow); \
                }                                                                                                              \
            } else {                                                                                                           \
                cancel_deferred_exec(wls_process_long_press_token);                                                            \
                wls_process_long_press_token = INVALID_DEFERRED_TOKEN;                                                         \
            }                                                                                                                  \
        } while (false)

    switch (keycode) {
        case KC_BT1: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                WLS_KEYCODE_EXEC(DEVS_BT1);
                hs_rgb_blink_set_timer(timer_read32());
            }

        } break;
        case KC_BT2: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                WLS_KEYCODE_EXEC(DEVS_BT2);
                hs_rgb_blink_set_timer(timer_read32());
            }
        } break;
        case KC_BT3: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                WLS_KEYCODE_EXEC(DEVS_BT3);
                hs_rgb_blink_set_timer(timer_read32());
            }
        } break;
        case KC_2G4: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_2g4) || (mode == hs_wireless) || (mode == hs_none)) {
                WLS_KEYCODE_EXEC(DEVS_2G4);
                hs_rgb_blink_set_timer(timer_read32());
            }
        } break;

        case KC_USB: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_2g4) || (mode == hs_wireless) || (mode == hs_none)) {
                WLS_KEYCODE_EXEC(DEVS_USB);
                hs_rgb_blink_set_timer(timer_read32());
            }
        } break;
        default:
            return true;
    }

    return false;
}
#endif

#ifdef RGBLIGHT_ENABLE
void im_rgblight_increase(void) {
    HSV rgb;
    uint8_t moude;
    static uint8_t mode = 0;

    moude = rgblight_get_mode();
    if (moude == 1) {
        rgb = rgblight_get_hsv();
        if (rgb.h == 0 && rgb.s != 0)
            mode = 3;
        else
            mode = 9;
        switch (rgb.h) {
            case 40: {
                mode = 4;
            } break;
            case 80: {
                mode = 5;
            } break;
            case 120: {
                mode = 6;
            } break;
            case 160: {
                mode = 7;
            } break;
            case 200: {
                mode = 8;
            } break;
            default:
                break;
        }
    }

    mode++;
    if (mode == 11) mode = 0;
    if (mode == 10) {
        rgb = rgblight_get_hsv();
        rgblight_sethsv(0, 255, rgb.v);
        rgblight_disable();
    } else {
        rgblight_enable();
        rgblight_mode(buff[mode]);
    }

    rgb = rgblight_get_hsv();
    switch (mode) {
        case 3: {
            rgblight_sethsv(0, 255, rgb.v);
        } break;
        case 4: {
            rgblight_sethsv(40, 255, rgb.v);
        } break;
        case 5: {
            rgblight_sethsv(80, 255, rgb.v);
        } break;
        case 6: {
            rgblight_sethsv(120, 255, rgb.v);
        } break;
        case 7: {
            rgblight_sethsv(160, 255, rgb.v);
        } break;
        case 8: {
            rgblight_sethsv(200, 255, rgb.v);
        } break;
        case 9: {
            rgblight_sethsv(0, 0, rgb.v);
        } break;
        case 0: {
            rgblight_set_speed(255);
        } break;
        default: {
            rgblight_set_speed(200);
        } break;
    }
}
#endif

bool process_record_kb(uint16_t keycode, keyrecord_t *record) {
    if (test_white_light_flag && record->event.pressed) {
        test_white_light_flag = false;
        rgb_matrix_set_color_all(0x00, 0x00, 0x00);
    }

#ifdef WIRELESS_ENABLE
    if (*md_getp_state() == MD_STATE_CONNECTED) {
        hs_rgb_blink_set_timer(timer_read32());
    }
#endif

    if (!process_record_user(keycode, record)) {
        return false;
    }

#ifdef WIRELESS_ENABLE
    if (process_record_wls(keycode, record) != true) {
        return false;
    }
#endif

    switch (keycode) {
        /* Intercept RM_TOGG so the RGB matrix engine never truly disables.
         * Instead we set brightness to 0 (noeeprom) which keeps the mode
         * and indicator callbacks running for battery, connection, NKRO, etc.
         * The real HSV config is preserved in EEPROM. */
        case RM_TOGG: {
            if (record->event.pressed) {
                if (!confinfo.rgb_off) {
                    confinfo.rgb_off = 1;
                    /* Immediate visual feedback — frame callback maintains it. */
                    HSV hsv = rgb_matrix_get_hsv();
                    rgb_matrix_sethsv_noeeprom(hsv.h, hsv.s, 0);
                } else {
                    confinfo.rgb_off = 0;
                    rgb_matrix_reload_from_eeprom();
                    board_base_val = rgb_matrix_get_hsv().v;
                }
                eeconfig_confinfo_update(confinfo.raw);
            }
            return false;
        } break;

        case QK_BOOT: {
            if (record->event.pressed) {
                dprintf("into boot!!!\r\n");
                eeconfig_disable();
                bootloader_jump();
            }
        } break;

#ifdef WIRELESS_ENABLE
        case BT_TEST: {
            if (record->event.pressed) {
                md_send_devctrl(0x62);
            }
            return false;
        } break;

        case HS_BATQ: {
            rk_bat_req_flag = (confinfo.devs != DEVS_USB) && record->event.pressed;
            return false;
        } break;
#endif

        case EE_CLR: {
            if (record->event.pressed) {
                ee_clr_timer = timer_read32();
            } else {
                ee_clr_timer = 0;
            }
            return false;
        } break;

        default:
            break;
    }

    return true;
}

void matrix_scan_kb(void) {
#ifdef WIRELESS_ENABLE
    /* Guard: matrix_scan_kb() can be called before keyboard_post_init_kb() (e.g. by
     * bootmagic, required by VIA). The wireless/smsg subsystem isn't initialised at
     * that point, so skip all wireless work until post-init has run. */
    if (!wireless_ready) return;

    static uint32_t hs_current_time = 0;
    uint8_t hs_now_mode;

    charging_state = readPin(HS_BAT_CABLE_PIN);
    bat_full_flag  = readPin(BAT_FULL_PIN);

    if (charging_state && bat_full_flag) {
        hs_now_mode = MD_SND_CMD_DEVCTRL_CHARGING_DONE;
    } else if (charging_state) {
        hs_now_mode = MD_SND_CMD_DEVCTRL_CHARGING;
    } else {
        hs_now_mode = MD_SND_CMD_DEVCTRL_CHARGING_STOP;
    }

    if (!hs_current_time || timer_elapsed32(hs_current_time) > 1000) {
        hs_current_time = timer_read32();
        md_send_devctrl(hs_now_mode);
        md_send_devctrl(MD_SND_CMD_DEVCTRL_INQVOL);
    }

    if (charging_state) {
        writePin(HS_LED_BOOSTING_PIN, 0);
    } else {
        writePin(HS_LED_BOOSTING_PIN, 1);
    }
#endif

    matrix_scan_user();
}

#ifdef RGB_MATRIX_ENABLE

#    ifdef WIRELESS_ENABLE
bool wls_rgb_indicator_reset        = false;
uint32_t wls_rgb_indicator_timer    = 0x00;
uint32_t wls_rgb_indicator_interval = 0;
uint32_t wls_rgb_indicator_times    = 0;
uint32_t wls_rgb_indicator_index    = 0;
RGB wls_rgb_indicator_rgb           = {0};

void rgb_matrix_wls_indicator_set(uint8_t index, RGB rgb, uint32_t interval, uint8_t times) {
    wls_rgb_indicator_timer = timer_read32();

    wls_rgb_indicator_index    = index;
    wls_rgb_indicator_interval = interval;
    wls_rgb_indicator_times    = times * 2;
    wls_rgb_indicator_rgb      = rgb;
}

void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset) {
    wls_rgb_indicator_reset = reset;

    if (confinfo.devs != wireless_get_current_devs()) {
        confinfo.devs = wireless_get_current_devs();
        if (confinfo.devs > 0 && confinfo.devs < 4) confinfo.last_btdevs = confinfo.devs;
        eeconfig_confinfo_update(confinfo.raw);
    }

    switch (new_devs) {
        case DEVS_USB: {
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_USB, (RGB){HS_LBACK_COLOR_USB}, 200, 1);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_USB, (RGB){HS_PAIR_COLOR_USB}, 500, 1);
            }
        } break;
        case DEVS_BT1: {
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT1, (RGB){HS_LBACK_COLOR_BT1}, 200, 1);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT1, (RGB){HS_PAIR_COLOR_BT1}, 500, 1);
            }
        } break;
        case DEVS_BT2: {
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT2, (RGB){HS_LBACK_COLOR_BT2}, 200, 1);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT2, (RGB){HS_PAIR_COLOR_BT2}, 500, 1);
            }
        } break;
        case DEVS_BT3: {
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT3, (RGB){HS_LBACK_COLOR_BT3}, 200, 1);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT3, (RGB){HS_PAIR_COLOR_BT3}, 500, 1);
            }
        } break;
        case DEVS_BT4: {
            if (reset) {
                rgb_matrix_wls_indicator_set(41, (RGB){RGB_BLUE}, 200, 1);
            } else {
                rgb_matrix_wls_indicator_set(41, (RGB){RGB_BLUE}, 500, 1);
            }
        } break;
        case DEVS_BT5: {
            if (reset) {
                rgb_matrix_wls_indicator_set(42, (RGB){RGB_BLUE}, 200, 1);
            } else {
                rgb_matrix_wls_indicator_set(42, (RGB){RGB_BLUE}, 500, 1);
            }
        } break;
        case DEVS_2G4: {
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_2G4, (RGB){HS_LBACK_COLOR_2G4}, 200, 1);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_2G4, (RGB){HS_LBACK_COLOR_2G4}, 500, 1);
            }
        } break;
        default:
            break;
    }
}

bool rgb_matrix_wls_indicator_cb(void) {
    if (*md_getp_state() != MD_STATE_CONNECTED) {
        if (!(wireless_get_current_devs() == DEVS_USB && USB_DRIVER.state == USB_ACTIVE)) wireless_devs_change_kb(wireless_get_current_devs(), wireless_get_current_devs(), wls_rgb_indicator_reset);
        return true;
    }

    // refresh led
    led_wakeup();

    return false;
}

void rgb_matrix_wls_indicator(void) {
    if (wls_rgb_indicator_timer) {
        if (timer_elapsed32(wls_rgb_indicator_timer) >= wls_rgb_indicator_interval) {
            wls_rgb_indicator_timer = timer_read32();

            if (wls_rgb_indicator_times) {
                wls_rgb_indicator_times--;
            }

            if (wls_rgb_indicator_times <= 0) {
                wls_rgb_indicator_timer = 0x00;
                if (rgb_matrix_wls_indicator_cb() != true) {
                    return;
                }
            }
        }

        if (wls_rgb_indicator_times % 2) {
            rgb_matrix_set_color(wls_rgb_indicator_index, wls_rgb_indicator_rgb.g, wls_rgb_indicator_rgb.r, wls_rgb_indicator_rgb.b);
        }
    }
}

void rgb_matrix_hs_bat_set(uint8_t index, RGB rgb, uint32_t interval, uint8_t times) {
    for (int i = 0; i < HS_RGB_BAT_COUNT; i++) {
        if (!hs_rgb_bat[i].active) {
            hs_rgb_bat[i].active   = true;
            hs_rgb_bat[i].timer    = timer_read32();
            hs_rgb_bat[i].interval = interval;
            hs_rgb_bat[i].times    = times * 2;
            hs_rgb_bat[i].index    = index;
            hs_rgb_bat[i].rgb      = rgb;
            break;
        }
    }
}

void rgb_matrix_hs_bat(void) {
    for (int i = 0; i < HS_RGB_BAT_COUNT; i++) {
        if (hs_rgb_bat[i].active) {
            if (timer_elapsed32(hs_rgb_bat[i].timer) >= hs_rgb_bat[i].interval) {
                hs_rgb_bat[i].timer = timer_read32();

                if (hs_rgb_bat[i].times) {
                    hs_rgb_bat[i].times--;
                }

                if (hs_rgb_bat[i].times <= 0) {
                    hs_rgb_bat[i].active = false;
                    hs_rgb_bat[i].timer  = 0x00;
                }
            }

            if (hs_rgb_bat[i].times % 2) {
                rgb_matrix_set_color(hs_rgb_bat[i].index, hs_rgb_bat[i].rgb.r, hs_rgb_bat[i].rgb.g, hs_rgb_bat[i].rgb.b);
            } else {
                rgb_matrix_set_color(hs_rgb_bat[i].index, 0x00, 0x00, 0x00);
            }
        }
    }
}

void bat_indicators(void) {
    static uint32_t battery_process_time = 0;

    if (charging_state && (bat_full_flag)) {
        battery_process_time = 0;
    } else if (charging_state) {
        battery_process_time = 0;
        rgb_matrix_set_color(HS_MATRIX_BLINK_INDEX_BAT, 0x00, 0xFF, 0x00);
    } else if (*md_getp_bat() <= BATTERY_CAPACITY_LOW) {
        rgb_matrix_hs_bat_set(HS_MATRIX_BLINK_INDEX_BAT, (RGB){0xFF, 0x00, 0x00}, 250, 1);

        if (*md_getp_bat() <= BATTERY_CAPACITY_STOP) {
            if (!battery_process_time) {
                battery_process_time = timer_read32();
            }

            if (battery_process_time && timer_elapsed32(battery_process_time) > 60000) {
                battery_process_time = 0;
                lower_sleep          = true;
                lpwr_set_timeout_manual(true);
            }
        }
    } else {
        battery_process_time = 0;
    }
}

#    endif

#endif

__attribute__((weak)) bool hs_reset_settings_user(void) {
    // Default implementation - can be overridden in keymap
    return true;
}

void rgb_matrix_hs_indicator_set(uint8_t index, RGB rgb, uint32_t interval, uint8_t times) {
    // Cancel any existing indicator on the same index
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].index == index) {
            hs_rgb_indicators[i].active = false;
            hs_rgb_indicators[i].timer  = 0;
        }
    }

    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (!hs_rgb_indicators[i].active) {
            hs_rgb_indicators[i].active   = true;
            hs_rgb_indicators[i].timer    = timer_read32();
            hs_rgb_indicators[i].interval = interval;
            hs_rgb_indicators[i].times    = times * 2 - 1;
            hs_rgb_indicators[i].index    = index;
            hs_rgb_indicators[i].rgb        = rgb;
            hs_rgb_indicators[i].current_val = 0;
            hs_rgb_indicators[i].blink_cb    = NULL;
            break;
        }
    }
}

void rgb_matrix_hs_set_remain_time(uint8_t index, uint8_t remain_time) {
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].index == index) {
            hs_rgb_indicators[i].times  = 0;
            hs_rgb_indicators[i].active = false;
            break;
        }
    }
}

/* Fade `current` toward `target` by an amount proportional to `elapsed_ms`.
 * Full sweep 0↔255 takes INDICATOR_FADE_MS milliseconds. */
static inline uint8_t fade_toward(uint8_t current, uint8_t target, uint16_t elapsed_ms) {
    if (current == target) return current;
    uint16_t max_step = (uint16_t)255 * elapsed_ms / INDICATOR_FADE_MS;
    if (max_step < 1) max_step = 1;
    if (current < target) {
        uint8_t gap = target - current;
        return current + (gap > max_step ? max_step : gap);
    } else {
        uint8_t gap = current - target;
        return current - (gap > max_step ? max_step : gap);
    }
}

/* Frame callback — the ONLY place that manipulates LED brightness/colors
 * for indicators and board dimming.  All other code just sets target values
 * (confinfo.rgb_off, hs_rgb_indicators[], board_base_val, etc.). */
void rgb_matrix_hs_indicator(void) {
    /* Compute elapsed time since last frame for time-based fading. */
    uint32_t now = timer_read32();
    uint16_t elapsed_ms = fade_last_time ? timer_elapsed32(fade_last_time) : 1;
    fade_last_time = now;

    bool any_hs_active = false;

    /* --- 1. Advance coarse blink timers & fade each indicator ----------- */
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (!hs_rgb_indicators[i].active) continue;
        any_hs_active = true;

        if (timer_elapsed32(hs_rgb_indicators[i].timer) >= hs_rgb_indicators[i].interval) {
            hs_rgb_indicators[i].timer = timer_read32();

            if (hs_rgb_indicators[i].times) {
                hs_rgb_indicators[i].times--;
            }

            if (hs_rgb_indicators[i].times <= 0) {
                /* Don't stop immediately — let current_val fade to 0 first. */
                if (hs_rgb_indicators[i].current_val == 0) {
                    hs_rgb_indicators[i].active = false;
                    hs_rgb_indicators[i].timer  = 0x00;
                    if (hs_rgb_indicators[i].blink_cb != NULL)
                        hs_rgb_indicators[i].blink_cb(i);
                    continue;
                }
            }
        }

        uint8_t target_val = (hs_rgb_indicators[i].times > 0 && hs_rgb_indicators[i].times % 2) ? 255 : 0;
        hs_rgb_indicators[i].current_val = fade_toward(hs_rgb_indicators[i].current_val, target_val, elapsed_ms);
    }

    /* --- 2. Fade board dimmer toward target ----------------------------- */
    bool wls_active = false;
#ifdef WIRELESS_ENABLE
    wls_active = wls_rgb_indicator_timer != 0;
#endif
    bool need_dim = any_hs_active || wls_active;
    uint8_t dim_target  = need_dim ? INDICATOR_BOARD_DIM : 255;
    board_dim_current   = fade_toward(board_dim_current, dim_target, elapsed_ms);

    /* --- 3. Apply board brightness -------------------------------------- *
     * effective = base × dim / 255.  When rgb_off, base is 0.
     * When fully restored (dim=255, !rgb_off), sync board_base_val from
     * the runtime value so user brightness changes (VIA, RM_VALU) are
     * picked up automatically. */
    uint8_t base      = confinfo.rgb_off ? 0 : board_base_val;
    uint8_t effective = (uint16_t)base * board_dim_current / 255;
    {
        HSV hsv = rgb_matrix_get_hsv();
        if (hsv.v != effective) {
            rgb_matrix_sethsv_noeeprom(hsv.h, hsv.s, effective);
        }
    }
    if (board_dim_current == 255 && !confinfo.rgb_off) {
        board_base_val = rgb_matrix_get_hsv().v;
    }

    /* --- 4. Paint indicator LEDs at full brightness --------------------- */
#ifdef WIRELESS_ENABLE
    if (wls_rgb_indicator_timer && (wls_rgb_indicator_times % 2)) {
        rgb_matrix_set_color(wls_rgb_indicator_index,
            wls_rgb_indicator_rgb.g, wls_rgb_indicator_rgb.r, wls_rgb_indicator_rgb.b);
    }
#endif

    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (!hs_rgb_indicators[i].active) continue;
        uint8_t v = hs_rgb_indicators[i].current_val;
        if (v > 0) {
            uint8_t r = (uint16_t)hs_rgb_indicators[i].rgb.r * v / 255;
            uint8_t g = (uint16_t)hs_rgb_indicators[i].rgb.g * v / 255;
            uint8_t b = (uint16_t)hs_rgb_indicators[i].rgb.b * v / 255;

            if (hs_rgb_indicators[i].index == 0xFF) {
                rgb_matrix_set_color_all(r, g, b);
            } else {
                rgb_matrix_set_color(hs_rgb_indicators[i].index, r, g, b);
            }
        }
    }
}

#ifdef WIRELESS_ENABLE
void hs_reset_settings(void) {
    enable_bat_indicators = false;
    eeconfig_init();
    eeconfig_update_rgb_matrix_default();

#    ifdef RGBLIGHT_ENABLE
    extern void rgblight_init(void);
    is_rgblight_initialized = false;
    rgblight_init();
    eeconfig_update_rgblight_default();
    rgblight_enable();
#    endif

    eeconfig_read_keymap(&keymap_config);

    if (hs_reset_settings_user() != true) {
        return;
    }
    hs_rgb_blink_set_timer(timer_read32());
    keyboard_post_init_kb();
}

void lpwr_wakeup_hook(void) {
    hs_mode_scan(false, confinfo.devs, confinfo.last_btdevs);

    gpio_write_pin_high(LED_POWER_EN_PIN);

    gpio_write_pin_high(HS_LED_BOOSTING_PIN);
}

void query(void) {
    if (rk_bat_req_flag) {
#    ifdef RGBLIGHT_ENABLE
        for (uint8_t i = 0; i < (RGB_MATRIX_LED_COUNT - RGBLED_NUM); i++) {
            rgb_matrix_set_color(i, 0, 0, 0);
        }
#    else
        rgb_matrix_set_color_all(0x00, 0x00, 0x00);
#    endif
        for (uint8_t i = 0; i < 10; i++) {
            uint8_t mi_index[10] = RGB_MATRIX_BAT_INDEX_MAP;
            if ((i < (*md_getp_bat() / 10)) || (i < 1)) {
                if (*md_getp_bat() >= (IM_BAT_REQ_LEVEL1_VAL)) {
                    rgb_matrix_set_color(mi_index[i], IM_BAT_REQ_LEVEL1_COLOR);
                } else if (*md_getp_bat() >= (IM_BAT_REQ_LEVEL2_VAL)) {
                    rgb_matrix_set_color(mi_index[i], IM_BAT_REQ_LEVEL2_COLOR);
                } else {
                    rgb_matrix_set_color(mi_index[i], IM_BAT_REQ_LEVEL3_COLOR);
                }
            } else {
                rgb_matrix_set_color(mi_index[i], 0x00, 0x00, 0x00);
            }
        }
    }
}
#endif

bool rgb_matrix_indicators_advanced_kb(uint8_t led_min, uint8_t led_max) {
    if (test_white_light_flag) {
        RGB rgb_test_open = hsv_to_rgb((HSV){.h = 0, .s = 0, .v = RGB_MATRIX_VAL_STEP * 5});
        rgb_matrix_set_color_all(rgb_test_open.r, rgb_test_open.g, rgb_test_open.b);

        return false;
    }
#ifdef RGBLIGHT_ENABLE
    if (rgb_matrix_indicators_advanced_user(led_min, led_max) != true) {
        return false;
    }
#endif

    if (ee_clr_timer && timer_elapsed32(ee_clr_timer) > 3000) {
#ifdef WIRELESS_ENABLE
        hs_reset_settings();
#else
        eeconfig_init();
        eeconfig_update_rgb_matrix_default();
        eeconfig_read_keymap(&keymap_config);
        keyboard_post_init_kb();
#endif
        ee_clr_timer = 0;
    }

    if (host_keyboard_led_state().caps_lock)
        rgb_matrix_set_color(HS_RGB_INDEX_CAPS, 0xFF, 0xFF, 0xFF);

#ifdef RGBLIGHT_ENABLE
    if (rgb_matrix_indicators_advanced_rgblight(led_min, led_max) != true) {
        return false;
    }
#endif

#ifdef WIRELESS_ENABLE
    rgb_matrix_wls_indicator();
    if (enable_bat_indicators && !inqbat_flag) {
        rgb_matrix_hs_bat();
        bat_indicators();
        bat_indicator_cnt = timer_read32();
    }

    if (!enable_bat_indicators) {
        if (timer_elapsed32(bat_indicator_cnt) > 2000) {
            enable_bat_indicators = true;
            bat_indicator_cnt     = timer_read32();
        }
    }

#endif

    rgb_matrix_hs_indicator();

#ifdef WIRELESS_ENABLE
    query();
#endif
    return true;
}
