// Copyright 2024 yangzheng20003 (@yangzheng20003)
// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include QMK_KEYBOARD_H
#include "eeconfig.h"
#include "m1_v5_uk.h"
#include "indicators/indicators.h"
#include "indicators/board.h"
#include "indicators/charge.h"
#include "indicators/battery.h"
#include "indicators/wls_indicator.h"
#include "wls/wls.h"
#include "wireless.h"
#include "usb_main.h"

typedef union {
    uint32_t raw;
    struct {
        uint8_t devs : 3;
        uint8_t last_btdevs : 3;
        uint8_t rgb_off : 1;
    };
} confinfo_t;
confinfo_t confinfo;

__attribute__((weak)) bool reset_settings_user(void);
void reset_settings(void);

bool     wireless_ready        = false;
bool     charging_state        = false;
bool     bat_full_flag         = false;
bool     enable_bat_indicators = true;
uint32_t bat_indicator_cnt     = 0;
bool     rk_bat_req_flag       = false;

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

/* Deferred wireless init — runs once on the first main-loop iteration,
 * after protocol_post_init() has set the default host driver. */
static uint32_t wireless_deferred_init(uint32_t trigger_time, void *cb_arg) {
    md_send_devctrl(MD_SND_CMD_DEVCTRL_FW_VERSION);
    md_send_devctrl(MD_SND_CMD_DEVCTRL_SLEEP_BT_EN);
    md_send_devctrl(MD_SND_CMD_DEVCTRL_SLEEP_2G4_EN);
    wireless_devs_change(!confinfo.devs, confinfo.devs, false);
    return 0;  /* don't repeat */
}

void keyboard_post_init_kb(void) {
    eeconfig_confinfo_init();

    /* Register per-LED faders in the central pool. */
    charge_fader = fader_register(LED_INDEX_CHARGE);
    caps_fader = fader_register(LED_INDEX_CAPS);
    {
        uint8_t bat_leds[10] = BAT_QUERY_LED_MAP;
        for (uint8_t i = 0; i < 10; i++)
            bat_query_faders[i] = fader_register(bat_leds[i]);
    }

    /* Capture the user's desired brightness. The fader starts at 0
     * and will smoothly bring it up (or keep it dark if rgb_off). */
    board_set_user_val(confinfo.rgb_off ? 0 : rgb_matrix_get_hsv().v);
    board_set_current_val(0);
    {
        hsv_t hsv = rgb_matrix_get_hsv();
        rgb_matrix_sethsv_noeeprom(hsv.h, hsv.s, 0);
    }

    gpio_set_pin_output(LED_POWER_EN_PIN);
    gpio_set_pin_output(LED_BOOST_PIN);

    gpio_write_pin_low(USB_POWER_EN_PIN);
    gpio_set_pin_output(USB_POWER_EN_PIN);

    setPinInput(BAT_CABLE_PIN);
    setPinInputHigh(BAT_FULL_PIN);

    wireless_init();
    wireless_ready = true;
    /* If USB cable is connected at boot, force USB mode. */
    if (readPin(BAT_CABLE_PIN)) {
        confinfo.devs = DEVS_USB;
    }
    /* Defer the transport switch: protocol_post_init() runs AFTER this
     * function and overwrites the host driver.  The deferred callback
     * fires on the first main-loop iteration, after all init is done. */
    defer_exec(1, wireless_deferred_init, NULL);

    keyboard_post_init_user();
}

void usb_power_connect(void) {
    gpio_write_pin_low(USB_POWER_EN_PIN);
}

void usb_power_disconnect(void) {
    gpio_write_pin_high(USB_POWER_EN_PIN);
}

void suspend_power_down_kb(void) {
    /* Non-blocking: advance the fade-down a bit each call.
     * The main loop still runs during USB suspend, so a keypress
     * triggers wakeup and the fader brings brightness back up. */
    board_set_suspending(true);

    /* The frame callback doesn't run during suspend, so drive the board
     * fader directly. */
    uint8_t board_val = board_update_fader(0, timer_read32());

    hsv_t hsv = rgb_matrix_get_hsv();
    rgb_matrix_sethsv_noeeprom(hsv.h, hsv.s, board_val);
    rgb_matrix_update_pwm_buffers();

    if (board_val == 0) {
        gpio_write_pin_low(LED_POWER_EN_PIN);
        gpio_write_pin_low(LED_BOOST_PIN);
    }

    suspend_power_down_user();
}

void suspend_wakeup_init_kb(void) {
    board_set_suspending(false);

    /* Skip transport reinitialization when locked — lock intentionally
     * killed all connectivity.  The unlock sequence restores it. */
    if (!kb_locked)
        wireless_devs_change(wireless_get_current_devs(), wireless_get_current_devs(), false);
    suspend_wakeup_init_user();
    wls_activity_reset();
}

void wireless_post_task(void) {
    wls_activity_hook(false);
}

uint32_t wls_process_long_press(uint32_t trigger_time, void *cb_arg) {
    uint16_t keycode = *((uint16_t *)cb_arg);

    switch (keycode) {
        case KC_BT1: wireless_devs_change(wireless_get_current_devs(), DEVS_BT1, true); break;
        case KC_BT2: wireless_devs_change(wireless_get_current_devs(), DEVS_BT2, true); break;
        case KC_BT3: wireless_devs_change(wireless_get_current_devs(), DEVS_BT3, true); break;
        case KC_BT4: wireless_devs_change(wireless_get_current_devs(), DEVS_BT4, true); break;
        case KC_BT5: wireless_devs_change(wireless_get_current_devs(), DEVS_BT5, true); break;
        case KC_2G4: wireless_devs_change(wireless_get_current_devs(), DEVS_2G4, true); break;
        default: break;
    }

    return 0;
}

static deferred_token wls_pair_token = INVALID_DEFERRED_TOKEN;

bool wls_is_pair_pending(void) {
    return wls_pair_token != INVALID_DEFERRED_TOKEN;
}

bool process_record_wls(uint16_t keycode, keyrecord_t *record) {
    static uint16_t keycode_shadow = 0x00;

    keycode_shadow = keycode;

#    ifndef WLS_KEYCODE_PAIR_TIME
#        define WLS_KEYCODE_PAIR_TIME 3000
#    endif

#    define WLS_KEYCODE_EXEC(wls_dev)                                                                                          \
        do {                                                                                                                   \
            if (record->event.pressed) {                                                                                       \
                if (wireless_get_current_devs() != wls_dev)                                                                    \
                    wireless_devs_change(wireless_get_current_devs(), wls_dev, false);                                         \
                if (wls_pair_token == INVALID_DEFERRED_TOKEN) {                                                  \
                    wls_pair_token = defer_exec(WLS_KEYCODE_PAIR_TIME, wls_process_long_press, &keycode_shadow); \
                }                                                                                                              \
            } else {                                                                                                           \
                cancel_deferred_exec(wls_pair_token);                                                            \
                wls_pair_token = INVALID_DEFERRED_TOKEN;                                                         \
            }                                                                                                                  \
        } while (false)

    switch (keycode) {
        case KC_BT1: WLS_KEYCODE_EXEC(DEVS_BT1); break;
        case KC_BT2: WLS_KEYCODE_EXEC(DEVS_BT2); break;
        case KC_BT3: WLS_KEYCODE_EXEC(DEVS_BT3); break;
        case KC_BT4: WLS_KEYCODE_EXEC(DEVS_BT4); break;
        case KC_BT5: WLS_KEYCODE_EXEC(DEVS_BT5); break;
        case KC_2G4: WLS_KEYCODE_EXEC(DEVS_2G4); break;
        case KC_USB: WLS_KEYCODE_EXEC(DEVS_USB); break;
        default:     return true;
    }

    wls_activity_reset();
    return false;
}

bool process_record_kb(uint16_t keycode, keyrecord_t *record) {
    if (kb_locked) {
        /* Still call process_record_user so the unlock sequence works,
         * but skip all wireless activity tracking and key processing. */
        process_record_user(keycode, record);
        return false;
    }

    if (wireless_is_connected()) {
        wls_activity_reset();
    }

    if (!process_record_user(keycode, record)) {
        return false;
    }

    if (process_record_wls(keycode, record) != true) {
        return false;
    }

    switch (keycode) {
        /* Intercept RM_TOGG so the RGB matrix engine never truly disables.
         * Instead we set brightness to 0 (noeeprom) which keeps the mode
         * and indicator callbacks running for battery, connection, NKRO, etc.
         * The real HSV config is preserved in EEPROM. */
        case RM_TOGG: {
            if (record->event.pressed) {
                if (!confinfo.rgb_off) {
                    confinfo.rgb_off = 1;
                    board_set_user_val(0);
                } else {
                    confinfo.rgb_off = 0;
                    rgb_matrix_reload_from_eeprom();
                    board_set_user_val(rgb_matrix_get_hsv().v);
                    /* Suppress flash: keep runtime at fader's current position
                     * so the fade-up is smooth from where we are. */
                    hsv_t hsv = rgb_matrix_get_hsv();
                    rgb_matrix_sethsv_noeeprom(hsv.h, hsv.s, board_get_current_val());
                }
                eeconfig_confinfo_update(confinfo.raw);
            }
            return false;
        } break;

        /* Intercept brightness keys: update board_user_val and EEPROM only.
         * The fader smoothly converges runtime val — no flash. */
        case RM_VALU: {
            if (record->event.pressed && !confinfo.rgb_off) {
                uint8_t v = board_get_user_val();
                v = (v > 255 - RGB_MATRIX_VAL_STEP) ? 255 : v + RGB_MATRIX_VAL_STEP;
                board_set_user_val(v);
                hsv_t hsv = rgb_matrix_get_hsv();
                rgb_matrix_sethsv(hsv.h, hsv.s, v);
            }
            return false;
        } break;

        case RM_VALD: {
            if (record->event.pressed && !confinfo.rgb_off) {
                uint8_t v = board_get_user_val();
                v = (v < RGB_MATRIX_VAL_STEP) ? 0 : v - RGB_MATRIX_VAL_STEP;
                board_set_user_val(v);
                hsv_t hsv = rgb_matrix_get_hsv();
                rgb_matrix_sethsv(hsv.h, hsv.s, v);
            }
            return false;
        } break;

        case QK_BOOT: {
            if (record->event.pressed) {
                eeconfig_disable();
                bootloader_jump();
            }
        } break;

        case KC_BATQ: {
            rk_bat_req_flag = record->event.pressed;
            return false;
        } break;

        case EE_CLR: {
            if (record->event.pressed) {
                reset_settings();
            }
            return false;
        } break;

        default:
            break;
    }

    return true;
}

void matrix_scan_kb(void) {
    /* Re-enable the RGB engine if LEDs are needed.  The frame callback
     * auto-disables it when all output reaches zero, but since the
     * callback itself stops running while disabled, we poll here. */
    if (!rgb_matrix_is_enabled() && indicators_leds_needed()) {
        rgb_matrix_enable_noeeprom();
    }

    /* Skip before init (bootmagic/VIA). */
    if (!wireless_ready) return;

    /* Always poll GPIO so the charge LED works even when locked. */
    charging_state = readPin(BAT_CABLE_PIN);
    bat_full_flag = readPin(BAT_FULL_PIN);

    /* Skip module commands and further processing when locked. */
    if (kb_locked) return;

    static uint32_t charge_poll_time = 0;
    uint8_t charge_cmd;

    if (charging_state && bat_full_flag) {
        charge_cmd = MD_SND_CMD_DEVCTRL_CHARGING_DONE;
    } else if (charging_state) {
        charge_cmd = MD_SND_CMD_DEVCTRL_CHARGING;
    } else {
        charge_cmd = MD_SND_CMD_DEVCTRL_CHARGING_STOP;
    }

    if (!charge_poll_time || timer_elapsed32(charge_poll_time) > 1000) {
        charge_poll_time = timer_read32();
        md_send_devctrl(charge_cmd);
        md_send_devctrl(MD_SND_CMD_DEVCTRL_INQVOL);
    }

    matrix_scan_user();
}

void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset) {
    /* Skip indicators and EEPROM when locked — the lock/unlock
     * sequence manages connectivity and indicators directly. */
    if (kb_locked) return;

    /* Persist device selection to EEPROM. */
    if (confinfo.devs != wireless_get_current_devs()) {
        confinfo.devs = wireless_get_current_devs();
        if (confinfo.devs > 0 && confinfo.devs < 4) confinfo.last_btdevs = confinfo.devs;
        eeconfig_confinfo_update(confinfo.raw);
    }

    /* Connection indicator: pairing (reset) blinks faster. */
    uint8_t  blinks   = (new_devs == DEVS_USB) ? USB_BLINK_COUNT
                       : reset                  ? WLS_PAIR_BLINK_COUNT
                                                : WLS_BLINK_COUNT;
    uint32_t interval = (new_devs == DEVS_USB) ? USB_BLINK_INTERVAL
                       : reset                  ? WLS_PAIR_BLINK_INTERVAL
                                                : WLS_BLINK_INTERVAL;

    /* LED index and color for each device. */
    static const uint8_t led_map[] = {
        [DEVS_USB] = LED_INDEX_USB, [DEVS_BT1] = LED_INDEX_BT1,
        [DEVS_BT2] = LED_INDEX_BT2, [DEVS_BT3] = LED_INDEX_BT3,
        [DEVS_BT4] = LED_INDEX_BT4, [DEVS_BT5] = LED_INDEX_BT5,
        [DEVS_2G4] = LED_INDEX_2G4,
    };
    static const rgb_t color_map[] = {
        [DEVS_USB] = {COLOR_USB}, [DEVS_BT1] = {COLOR_BT1},
        [DEVS_BT2] = {COLOR_BT2}, [DEVS_BT3] = {COLOR_BT3},
        [DEVS_BT4] = {COLOR_BT4}, [DEVS_BT5] = {COLOR_BT5},
        [DEVS_2G4] = {COLOR_2G4},
    };

    if (new_devs < ARRAY_SIZE(led_map))
        wls_indicator_set(led_map[new_devs], color_map[new_devs], interval, blinks);
}

__attribute__((weak)) bool reset_settings_user(void) {
    return true;
}

void reset_settings(void) {
    enable_bat_indicators = false;
    eeconfig_init();
    eeconfig_update_rgb_matrix_default();
    eeconfig_read_keymap(&keymap_config);

    if (reset_settings_user() != true) {
        return;
    }
    wls_activity_reset();
    keyboard_post_init_kb();
}

bool rgb_matrix_indicators_advanced_kb(uint8_t led_min, uint8_t led_max) {
    if (rgb_matrix_indicators_advanced_user(led_min, led_max) != true) {
        return false;
    }

    if (enable_bat_indicators) {
        charge_update();
        bat_indicator_cnt = timer_read32();
    }

    if (!enable_bat_indicators) {
        if (timer_elapsed32(bat_indicator_cnt) > 2000) {
            enable_bat_indicators = true;
            bat_indicator_cnt     = timer_read32();
        }
    }

    /* bat_query_update must run before indicator_frame so the battery
     * bar targets are set before fader_update() runs on them. */
    bat_query_update();

    indicator_frame();
    return true;
}
