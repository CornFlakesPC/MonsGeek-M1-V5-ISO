// Copyright 2024 yangzheng20003 (@yangzheng20003)
// SPDX-License-Identifier: GPL-2.0-or-later

#include QMK_KEYBOARD_H
#include "eeconfig.h"
#include "m1_v5_uk.h"
#include "indicators/indicators.h"
#include "indicators/battery.h"

#ifdef WIRELESS_ENABLE
#    include "indicators/wls_indicator.h"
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


// Weak function declaration for user override
__attribute__((weak)) bool hs_reset_settings_user(void);
void hs_reset_settings(void);

uint32_t post_init_timer       = 0x00;
bool     wireless_ready        = false;
bool     inqbat_flag           = false;
bool     mac_status            = false;
bool     charging_state        = false;
bool     bat_full_flag         = false;
bool     enable_bat_indicators = true;
uint32_t bat_indicator_cnt     = 0;
bool     lower_sleep           = false;
bool     rk_bat_req_flag       = false;
uint8_t  buff[]                = {14, 8, 2, 1, 1, 1, 1, 1, 1, 1, 0};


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

    /* Capture the user's desired brightness. The fader starts at 0
     * and will smoothly bring it up (or keep it dark if rgb_off). */
    fader_set_board_user_val(confinfo.rgb_off ? 0 : rgb_matrix_get_hsv().v);
    fader_set_board_current_val(0);
    {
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
    /* Non-blocking: advance the fade-down a bit each call.
     * The main loop still runs during USB suspend, so a keypress
     * triggers wakeup and the fader brings brightness back up. */
    fader_set_suspending(true);

    /* The frame callback doesn't run during suspend, so drive the board
     * fader directly.  fader_set_target + fader_update handle timing. */
    uint32_t now = timer_read32();
    fader_t *board = fader_get_board();
    fader_set_target(board, 0, now);
    fader_update(board, now);

    HSV hsv = rgb_matrix_get_hsv();
    rgb_matrix_sethsv_noeeprom(hsv.h, hsv.s, board->value);
    rgb_matrix_update_pwm_buffers();

    if (board->value == 0) {
        gpio_write_pin_low(LED_POWER_EN_PIN);
        gpio_write_pin_low(HS_LED_BOOSTING_PIN);
    }

    suspend_power_down_user();
}

void suspend_wakeup_init_kb(void) {
    /* Power pins back on — the frame callback takes over from here. */
    gpio_write_pin_high(LED_POWER_EN_PIN);
    gpio_write_pin_high(HS_LED_BOOSTING_PIN);
    fader_set_suspending(false);

    /* Don't reset board_current_val — the fader resumes from wherever
     * the fade-down was interrupted, giving a smooth reversal. */

    wireless_devs_change(wireless_get_current_devs(), wireless_get_current_devs(), false);
    suspend_wakeup_init_user();
    hs_rgb_blink_set_timer(timer_read32());
}

/* Block external sleep timeouts (usb_remote_wakeup, hs_rgb_blink_hook)
 * while blink indicators are still running.  The indicator completion
 * callback is the primary sleep trigger — it fires lpwr_set_timeout_manual
 * after the last blink, at which point this hook returns true and the
 * timeout goes through immediately. */
bool lpwr_is_allow_timeout_hook(void) {
    return !indicators_any_blink_active();
}

/* Override the weak base implementation.  The default in lowpower.c
 * unconditionally blocks timeout when USB_DRIVER.state == USB_ACTIVE,
 * which prevents sleep when USB is selected but no cable is connected
 * (the USB peripheral stays ACTIVE even without VBUS).  We gate the
 * block on charging_state (cable-detect pin) instead. */
bool lpwr_is_allow_timeout(void) {
    uint32_t timeout = lpwr_timeout_value_read();

    if (!lpwr_is_allow_timeout_hook()) {
        lpwr_set_timeout_manual(false);
        return false;
    }

    /* Block timeout only when USB is actively connected to a host. */
    if (wireless_get_current_devs() == DEVS_USB &&
        USB_DRIVER.state == USB_ACTIVE && charging_state) {
        lpwr_set_timeout_manual(false);
        return false;
    }

    if (lpwr_get_timeout_manual() || (timeout && (last_input_activity_elapsed() >= timeout))) {
        lpwr_set_timeout_manual(false);
        return true;
    }

    return false;
}

bool lpwr_is_allow_presleep_hook(void) {
    if (!fader_is_suspending()) {
        /* First call: start the fade-down. */
        fader_set_suspending(true);
        fader_set_presleep_start(timer_read32());
    }

    /* If new input arrived since we started fading, abort sleep. */
    if (last_input_activity_elapsed() < timer_elapsed32(fader_get_presleep_start())) {
        fader_set_suspending(false);
        lpwr_set_state(LPWR_NORMAL);
        return false;
    }

    /* Disconnect USB if in USB mode and not charging (from default impl). */
    if ((wireless_get_current_devs() == DEVS_USB) && (!charging_state)) {
        if (USB_DRIVER.state != USB_STOP) {
            usb_power_disconnect();
            usbDisconnectBus(&USBD1);
            usbStop(&USBD1);
        }
    }

    /* Wait for all faders to reach zero before allowing sleep. */
    if (fader_get_board_current_val() > 0) return false;
    if (bat_charge_r.value | bat_charge_g.value | bat_charge_b.value) return false;
    extern fader_t caps_lock_fader;
    if (caps_lock_fader.value > 0) return false;
    for (uint8_t i = 0; i < 10; i++) {
        if (bat_query_faders[i].value > 0) return false;
    }
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].fader.value > 0) return false;
    }

    /* Fade complete — cut power before sleep. */
    gpio_write_pin_low(LED_POWER_EN_PIN);
    gpio_write_pin_low(HS_LED_BOOSTING_PIN);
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

    /* charging_state is updated in matrix_scan_kb. */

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
        case KC_BT4: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                wireless_devs_change(wireless_get_current_devs(), DEVS_BT4, true);
            }
        } break;
        case KC_BT5: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                wireless_devs_change(wireless_get_current_devs(), DEVS_BT5, true);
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
        case KC_BT4: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                WLS_KEYCODE_EXEC(DEVS_BT4);
                hs_rgb_blink_set_timer(timer_read32());
            }
        } break;
        case KC_BT5: {
            uint8_t mode = confinfo.devs;
            hs_modeio_detection(true, &mode, confinfo.last_btdevs);
            if ((mode == hs_bt) || (mode == hs_wireless) || (mode == hs_none)) {
                WLS_KEYCODE_EXEC(DEVS_BT5);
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
                    fader_set_board_user_val(0);
                } else {
                    confinfo.rgb_off = 0;
                    rgb_matrix_reload_from_eeprom();
                    fader_set_board_user_val(rgb_matrix_get_hsv().v);
                    /* Suppress flash: keep runtime at fader's current position
                     * so the fade-up is smooth from where we are. */
                    HSV hsv = rgb_matrix_get_hsv();
                    rgb_matrix_sethsv_noeeprom(hsv.h, hsv.s, fader_get_board_current_val());
                }
                eeconfig_confinfo_update(confinfo.raw);
            }
            return false;
        } break;

        /* Intercept brightness keys: update board_user_val and EEPROM only.
         * The fader smoothly converges runtime val — no flash. */
        case RM_VALU: {
            if (record->event.pressed && !confinfo.rgb_off) {
                uint8_t v = fader_get_board_user_val();
                v = (v > 255 - RGB_MATRIX_VAL_STEP) ? 255 : v + RGB_MATRIX_VAL_STEP;
                fader_set_board_user_val(v);
                HSV hsv = rgb_matrix_get_hsv();
                rgb_matrix_sethsv(hsv.h, hsv.s, v);
            }
            return false;
        } break;

        case RM_VALD: {
            if (record->event.pressed && !confinfo.rgb_off) {
                uint8_t v = fader_get_board_user_val();
                v = (v < RGB_MATRIX_VAL_STEP) ? 0 : v - RGB_MATRIX_VAL_STEP;
                fader_set_board_user_val(v);
                HSV hsv = rgb_matrix_get_hsv();
                rgb_matrix_sethsv(hsv.h, hsv.s, v);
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
        case HS_BATQ: {
            rk_bat_req_flag = record->event.pressed;
            return false;
        } break;
#endif

        case EE_CLR: {
            if (record->event.pressed) {
#ifdef WIRELESS_ENABLE
                hs_reset_settings();
#else
                eeconfig_init();
                eeconfig_update_rgb_matrix_default();
                eeconfig_read_keymap(&keymap_config);
                keyboard_post_init_kb();
#endif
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

    {
        bool was_charging = charging_state;
        charging_state = readPin(HS_BAT_CABLE_PIN);

        /* Detect USB cable removal: force DISCONNECTED state so the
         * connection indicator starts blinking (like BT disconnect). */
        if (was_charging && !charging_state && wireless_get_current_devs() == DEVS_USB) {
            *md_getp_state() = MD_STATE_DISCONNECTED;
            hs_rgb_blink_set_timer(0x00);
        }
    }
    bat_full_flag = readPin(BAT_FULL_PIN);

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

#endif

    matrix_scan_user();
}

#ifdef WIRELESS_ENABLE
void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset) {
    if (confinfo.devs != wireless_get_current_devs()) {
        confinfo.devs = wireless_get_current_devs();
        if (confinfo.devs > 0 && confinfo.devs < 4) confinfo.last_btdevs = confinfo.devs;
        eeconfig_confinfo_update(confinfo.raw);
    }

    uint8_t blinks;
    if (new_devs == DEVS_USB)
        blinks = HS_USB_BLINK_COUNT;
    else if (reset)
        blinks = HS_WLS_PAIR_BLINK_COUNT;
    else
        blinks = HS_WLS_BLINK_COUNT;

    switch (new_devs) {
        case DEVS_USB: {
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_USB, (RGB){HS_LBACK_COLOR_USB}, 200, blinks);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_USB, (RGB){HS_PAIR_COLOR_USB}, 500, blinks);
            }
        } break;
        case DEVS_BT1: {
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT1, (RGB){HS_LBACK_COLOR_BT1}, 200, blinks);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT1, (RGB){HS_PAIR_COLOR_BT1}, 500, blinks);
            }
        } break;
        case DEVS_BT2: {
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT2, (RGB){HS_LBACK_COLOR_BT2}, 200, blinks);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT2, (RGB){HS_PAIR_COLOR_BT2}, 500, blinks);
            }
        } break;
        case DEVS_BT3: {
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT3, (RGB){HS_LBACK_COLOR_BT3}, 200, blinks);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT3, (RGB){HS_PAIR_COLOR_BT3}, 500, blinks);
            }
        } break;
        case DEVS_BT4: {
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT4, (RGB){HS_LBACK_COLOR_BT4}, 200, blinks);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT4, (RGB){HS_PAIR_COLOR_BT4}, 500, blinks);
            }
        } break;
        case DEVS_BT5: {
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT5, (RGB){HS_LBACK_COLOR_BT5}, 200, blinks);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_BT5, (RGB){HS_PAIR_COLOR_BT5}, 500, blinks);
            }
        } break;
        case DEVS_2G4: {
            if (reset) {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_2G4, (RGB){HS_LBACK_COLOR_2G4}, 200, blinks);
            } else {
                rgb_matrix_wls_indicator_set(HS_RGB_BLINK_INDEX_2G4, (RGB){HS_LBACK_COLOR_2G4}, 500, blinks);
            }
        } break;
        default:
            break;
    }
}
#endif

__attribute__((weak)) bool hs_reset_settings_user(void) {
    // Default implementation - can be overridden in keymap
    return true;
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

    /* Reset fader for smooth fade-up from black. */
    fader_set_suspending(false);
    fader_set_board_current_val(0);

    /* Power pins on — frame callback takes over management from here. */
    gpio_write_pin_high(LED_POWER_EN_PIN);
    gpio_write_pin_high(HS_LED_BOOSTING_PIN);
}

#endif

bool rgb_matrix_indicators_advanced_kb(uint8_t led_min, uint8_t led_max) {
    if (rgb_matrix_indicators_advanced_user(led_min, led_max) != true) {
        return false;
    }



#ifdef RGBLIGHT_ENABLE
    if (rgb_matrix_indicators_advanced_rgblight(led_min, led_max) != true) {
        return false;
    }
#endif

#ifdef WIRELESS_ENABLE
    if (enable_bat_indicators && !inqbat_flag) {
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
    bat_query_update();
#endif
    return true;
}
