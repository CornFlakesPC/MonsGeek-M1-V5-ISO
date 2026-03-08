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

/* Board brightness fader state. */
static uint8_t  board_user_val    = 0;   // user's desired brightness (set by keys/init)
static uint8_t  board_current_val = 0;   // fader output (applied each frame)
static uint8_t  board_indicator_dim = INDICATOR_BOARD_DIM;
static uint32_t fade_last_time    = 0;   // timestamp for time-based fading
static bool     suspending        = false;
static uint32_t presleep_start    = 0;     // timestamp when fade-down started

/* Status LED faders (separate from indicators — don't dim the board). */
static RGB      bat_charge_current = {0};
static RGB      bat_charge_target  = {0};
static uint8_t  caps_lock_val     = 0;
static uint8_t  caps_lock_target  = 0;

/* Battery query display (Fn+Space) — own fader array, dims the board.
 * target[]: 0 or 255 (on/off, uniform fade rate).
 * brightness[]: per-LED max brightness (handles fractional bars). */
static uint8_t  bat_query_val[10]        = {0};
static uint8_t  bat_query_target[10]     = {0};
static uint8_t  bat_query_brightness[10] = {0};
static RGB      bat_query_color          = {0};

static inline uint8_t fade_toward(uint8_t current, uint8_t target, uint16_t elapsed_ms);
static void hs_indicator_set_internal(uint8_t index, RGB rgb, uint32_t interval, uint8_t times, void (*cb)(uint8_t));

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

    /* Capture the user's desired brightness. The fader starts at 0
     * and will smoothly bring it up (or keep it dark if rgb_off). */
    board_user_val    = confinfo.rgb_off ? 0 : rgb_matrix_get_hsv().v;
    board_current_val = 0;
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
    suspending = true;

    uint32_t now = timer_read32();
    uint16_t elapsed = fade_last_time ? timer_elapsed32(fade_last_time) : 1;
    fade_last_time = now;

    board_current_val = fade_toward(board_current_val, 0, elapsed);
    HSV hsv = rgb_matrix_get_hsv();
    rgb_matrix_sethsv_noeeprom(hsv.h, hsv.s, board_current_val);
    rgb_matrix_update_pwm_buffers();

    /* Power pins are managed by the frame callback, but it doesn't
     * run during suspend — cut power once the fade completes. */
    if (board_current_val == 0) {
        gpio_write_pin_low(LED_POWER_EN_PIN);
        gpio_write_pin_low(HS_LED_BOOSTING_PIN);
    }

    suspend_power_down_user();
}

void suspend_wakeup_init_kb(void) {
    /* Power pins back on — the frame callback takes over from here. */
    gpio_write_pin_high(LED_POWER_EN_PIN);
    gpio_write_pin_high(HS_LED_BOOSTING_PIN);
    suspending = false;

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
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].blink_cb != NULL)
            return false;
    }
    return true;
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
    if (!suspending) {
        /* First call: start the fade-down. */
        suspending = true;
        presleep_start = timer_read32();
    }

    /* If new input arrived since we started fading, abort sleep. */
    if (last_input_activity_elapsed() < timer_elapsed32(presleep_start)) {
        suspending = false;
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
    if (board_current_val > 0) return false;
    if (bat_charge_current.r | bat_charge_current.g | bat_charge_current.b) return false;
    if (caps_lock_val > 0) return false;
    for (uint8_t i = 0; i < 10; i++) {
        if (bat_query_val[i] > 0) return false;
    }
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].current_val > 0) return false;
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
                    board_user_val = 0;
                } else {
                    confinfo.rgb_off = 0;
                    rgb_matrix_reload_from_eeprom();
                    board_user_val = rgb_matrix_get_hsv().v;
                    /* Suppress flash: keep runtime at fader's current position
                     * so the fade-up is smooth from where we are. */
                    HSV hsv = rgb_matrix_get_hsv();
                    rgb_matrix_sethsv_noeeprom(hsv.h, hsv.s, board_current_val);
                }
                eeconfig_confinfo_update(confinfo.raw);
            }
            return false;
        } break;

        /* Intercept brightness keys: update board_user_val and EEPROM only.
         * The fader smoothly converges runtime val — no flash. */
        case RM_VALU: {
            if (record->event.pressed && !confinfo.rgb_off) {
                board_user_val = (board_user_val > 255 - RGB_MATRIX_VAL_STEP)
                    ? 255 : board_user_val + RGB_MATRIX_VAL_STEP;
                HSV hsv = rgb_matrix_get_hsv();
                rgb_matrix_sethsv(hsv.h, hsv.s, board_user_val);
            }
            return false;
        } break;

        case RM_VALD: {
            if (record->event.pressed && !confinfo.rgb_off) {
                board_user_val = (board_user_val < RGB_MATRIX_VAL_STEP)
                    ? 0 : board_user_val - RGB_MATRIX_VAL_STEP;
                HSV hsv = rgb_matrix_get_hsv();
                rgb_matrix_sethsv(hsv.h, hsv.s, board_user_val);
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
            rk_bat_req_flag = record->event.pressed;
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

#endif

    matrix_scan_user();
}

#ifdef RGB_MATRIX_ENABLE

#    ifdef WIRELESS_ENABLE
void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset);

static void wls_indicator_blink_cb(uint8_t idx) {
    (void)idx;
    if (*md_getp_state() == MD_STATE_CONNECTED) {
        led_wakeup();
    } else {
        /* All blinks exhausted without a connection — request sleep.
         * The lpwr_is_allow_timeout_hook blocks external timeouts while
         * blink indicators are active, so this callback is the primary
         * sleep trigger for the disconnected case. */
        lpwr_set_timeout_manual(true);
    }
}

void rgb_matrix_wls_indicator_set(uint8_t index, RGB rgb, uint32_t interval, uint8_t times) {
    hs_indicator_set_internal(index, rgb, interval, times, wls_indicator_blink_cb);
}

void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset) {
    if (confinfo.devs != wireless_get_current_devs()) {
        confinfo.devs = wireless_get_current_devs();
        if (confinfo.devs > 0 && confinfo.devs < 4) confinfo.last_btdevs = confinfo.devs;
        eeconfig_confinfo_update(confinfo.raw);
    }

    uint8_t blinks = (new_devs == DEVS_USB) ? HS_USB_BLINK_COUNT : HS_WLS_BLINK_COUNT;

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
                rgb_matrix_wls_indicator_set(41, (RGB){RGB_BLUE}, 200, blinks);
            } else {
                rgb_matrix_wls_indicator_set(41, (RGB){RGB_BLUE}, 500, blinks);
            }
        } break;
        case DEVS_BT5: {
            if (reset) {
                rgb_matrix_wls_indicator_set(42, (RGB){RGB_BLUE}, 200, blinks);
            } else {
                rgb_matrix_wls_indicator_set(42, (RGB){RGB_BLUE}, 500, blinks);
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

static bool hs_indicator_active_for_index(uint8_t index) {
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].index == index)
            return true;
    }
    return false;
}



void bat_indicators(void) {
    static uint32_t battery_process_time = 0;

    /* Charging LED color target — faded per-channel by the frame callback.
     * Yellow while charging, green when full, off when unplugged. */
    if (charging_state && !bat_full_flag) {
        bat_charge_target = (RGB){.r = 0xFF, .g = 0xFF, .b = 0x00}; // yellow
    } else if (charging_state && bat_full_flag) {
        bat_charge_target = (RGB){.r = 0x00, .g = 0xFF, .b = 0x00}; // green
    } else {
        bat_charge_target = (RGB){.r = 0x00, .g = 0x00, .b = 0x00}; // off
    }

    if (!charging_state && *md_getp_bat() <= BATTERY_CAPACITY_LOW) {
        if (!hs_indicator_active_for_index(HS_MATRIX_BLINK_INDEX_BAT))
            rgb_matrix_hs_indicator_set(HS_MATRIX_BLINK_INDEX_BAT, (RGB){0xFF, 0x00, 0x00}, 250, 1);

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

static void hs_indicator_set_internal(uint8_t index, RGB rgb, uint32_t interval, uint8_t times, void (*cb)(uint8_t)) {
    // Cancel any existing indicator on the same index
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].index == index) {
            hs_rgb_indicators[i].active = false;
            hs_rgb_indicators[i].timer  = 0;
        }
    }

    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (!hs_rgb_indicators[i].active) {
            hs_rgb_indicators[i].active      = true;
            hs_rgb_indicators[i].timer       = timer_read32();
            hs_rgb_indicators[i].interval    = interval;
            hs_rgb_indicators[i].times       = times * 2 - 1;
            hs_rgb_indicators[i].index       = index;
            hs_rgb_indicators[i].rgb         = rgb;
            hs_rgb_indicators[i].current_val = 0;
            hs_rgb_indicators[i].blink_cb    = cb;
            break;
        }
    }
}

void rgb_matrix_hs_indicator_set(uint8_t index, RGB rgb, uint32_t interval, uint8_t times) {
    hs_indicator_set_internal(index, rgb, interval, times, NULL);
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
 * (confinfo.rgb_off, hs_rgb_indicators[], board_user_val, etc.). */
void rgb_matrix_hs_indicator(void) {
    /* Compute elapsed time since last frame for time-based fading. */
    uint32_t now = timer_read32();
    uint16_t elapsed_ms = fade_last_time ? timer_elapsed32(fade_last_time) : 1;
    fade_last_time = now;

    /* When suspending (USB or wireless presleep), drive all targets to zero
     * so every fader fades out smoothly before power is cut. */
    if (suspending) {
        caps_lock_target = 0;
        bat_charge_target = (RGB){0, 0, 0};
        for (uint8_t i = 0; i < 10; i++) bat_query_target[i] = 0;
        for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
            if (hs_rgb_indicators[i].active) hs_rgb_indicators[i].times = 0;
        }
    }

    bool any_hs_active = false;

    /* --- 1. Advance coarse blink timers & fade each indicator ----------- */
    for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
        if (!hs_rgb_indicators[i].active) continue;

        /* Cancel remaining blink cycles immediately on connection so the
         * indicator fades out and the completion callback sees CONNECTED. */
        if (*md_getp_state() == MD_STATE_CONNECTED &&
            hs_rgb_indicators[i].blink_cb != NULL && hs_rgb_indicators[i].times > 0) {
            hs_rgb_indicators[i].times = 0;
        }

        any_hs_active = true;

        /* interval == 0 means persistent (stays on until cancelled). */
        if (hs_rgb_indicators[i].interval > 0 &&
            timer_elapsed32(hs_rgb_indicators[i].timer) >= hs_rgb_indicators[i].interval) {
            hs_rgb_indicators[i].timer = timer_read32();

            if (hs_rgb_indicators[i].times) {
                hs_rgb_indicators[i].times--;
            }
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

        uint8_t target_val = (hs_rgb_indicators[i].times > 0 && hs_rgb_indicators[i].times % 2) ? 255 : 0;
        hs_rgb_indicators[i].current_val = fade_toward(hs_rgb_indicators[i].current_val, target_val, elapsed_ms);
    }

    /* --- 2. Fade board brightness toward target -------------------------- *
     * Target pointer: points to board_indicator_dim when indicators are
     * active (and user val is above the dim level), otherwise to
     * board_user_val so the fader tracks the user's live setting. */
    bool bat_query_visible = false;
    for (uint8_t i = 0; i < 10; i++) {
        if (bat_query_val[i] > 0 || bat_query_target[i] > 0) { bat_query_visible = true; break; }
    }
    if (suspending) {
        board_current_val = fade_toward(board_current_val, 0, elapsed_ms);
    } else {
        bool need_dim = (any_hs_active || bat_query_visible) && board_user_val > INDICATOR_BOARD_DIM;
        const uint8_t *brightness_target = need_dim ? &board_indicator_dim : &board_user_val;
        board_current_val = fade_toward(board_current_val, *brightness_target, elapsed_ms);
    }

    /* --- 3. Apply brightness to the effect engine ----------------------- */
    {
        HSV hsv = rgb_matrix_get_hsv();
        if (hsv.v != board_current_val) {
            rgb_matrix_sethsv_noeeprom(hsv.h, hsv.s, board_current_val);
        }
    }

    /* --- 4. Paint indicator LEDs at full brightness --------------------- */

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

    /* --- 5. Status LEDs (own faders, don't dim the board) --------------- */
    bat_charge_current.r = fade_toward(bat_charge_current.r, bat_charge_target.r, elapsed_ms);
    bat_charge_current.g = fade_toward(bat_charge_current.g, bat_charge_target.g, elapsed_ms);
    bat_charge_current.b = fade_toward(bat_charge_current.b, bat_charge_target.b, elapsed_ms);
    if (bat_charge_current.r | bat_charge_current.g | bat_charge_current.b) {
        rgb_matrix_set_color(HS_MATRIX_BLINK_INDEX_BAT, bat_charge_current.r, bat_charge_current.g, bat_charge_current.b);
    }

    caps_lock_val = fade_toward(caps_lock_val, caps_lock_target, elapsed_ms);
    if (caps_lock_val > 0) {
        rgb_matrix_set_color(HS_RGB_INDEX_CAPS, caps_lock_val, caps_lock_val, caps_lock_val);
    }

    /* --- 6. Battery query display (dims the board, fades per-LED) ------- */
    {
        uint8_t mi_index[10] = RGB_MATRIX_BAT_INDEX_MAP;
        for (uint8_t i = 0; i < 10; i++) {
            bat_query_val[i] = fade_toward(bat_query_val[i], bat_query_target[i], elapsed_ms);
            if (bat_query_val[i] > 0) {
                /* Scale by both fader (uniform fade-in/out) and per-LED brightness (fractional bar). */
                uint8_t v = (uint16_t)bat_query_val[i] * bat_query_brightness[i] / 255;
                uint8_t r = (uint16_t)bat_query_color.r * v / 255;
                uint8_t g = (uint16_t)bat_query_color.g * v / 255;
                uint8_t b = (uint16_t)bat_query_color.b * v / 255;
                rgb_matrix_set_color(mi_index[i], r, g, b);
            }
        }
    }

    /* --- 7. LED power management ---------------------------------------- *
     * Turn off the power/boost pins when nothing is visible to save power.
     * Boost converter must stay off while charging (USB 5V powers LEDs). */
#ifdef LED_POWER_EN_PIN
    if (!suspending) {
        bool leds_needed = board_current_val > 0
            || (bat_charge_current.r | bat_charge_current.g | bat_charge_current.b)
            || caps_lock_val > 0
            || bat_query_visible;
        if (!leds_needed) {
            for (int i = 0; i < HS_RGB_INDICATOR_COUNT && !leds_needed; i++) {
                if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].current_val > 0)
                    leds_needed = true;
            }
        }

        gpio_write_pin(LED_POWER_EN_PIN, leds_needed);
        gpio_write_pin(HS_LED_BOOSTING_PIN, leds_needed && !charging_state);
    }
#endif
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
    suspending = false;
    board_current_val = 0;
    fade_last_time = 0;

    /* Power pins on — frame callback takes over management from here. */
    gpio_write_pin_high(LED_POWER_EN_PIN);
    gpio_write_pin_high(HS_LED_BOOSTING_PIN);
}

void query(void) {
    if (rk_bat_req_flag) {
        /* Update targets every frame for real-time display. */
        uint8_t bat = *md_getp_bat();

        if (bat >= IM_BAT_REQ_LEVEL1_VAL) {
            bat_query_color = (RGB){IM_BAT_REQ_LEVEL1_COLOR};
        } else if (bat >= IM_BAT_REQ_LEVEL2_VAL) {
            bat_query_color = (RGB){IM_BAT_REQ_LEVEL2_COLOR};
        } else {
            bat_query_color = (RGB){IM_BAT_REQ_LEVEL3_COLOR};
        }

        for (uint8_t i = 0; i < 10; i++) {
            uint8_t lo = i * 10;
            uint8_t hi = lo + 10;
            if (bat >= hi) {
                bat_query_target[i] = 255;
                bat_query_brightness[i] = 255;
            } else if (bat <= lo) {
                bat_query_target[i] = 0;
                bat_query_brightness[i] = 0;
            } else {
                /* Fractional bar: fades in at the same rate as full bars,
                 * but brightness is scaled to the fractional amount. */
                bat_query_target[i] = 255;
                bat_query_brightness[i] = (uint16_t)(bat - lo) * 255 / 10;
            }
        }
    } else if (!rk_bat_req_flag) {
        for (uint8_t i = 0; i < 10; i++) {
            bat_query_target[i] = 0;
        }
    }
}
#endif

bool rgb_matrix_indicators_advanced_kb(uint8_t led_min, uint8_t led_max) {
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

    caps_lock_target = host_keyboard_led_state().caps_lock ? 255 : 0;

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
    query();
#endif
    return true;
}
