// Copyright 2024 yangzheng20003 (@yangzheng20003)
// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

#include QMK_KEYBOARD_H
#include "mousekey.h"
#include "config.h"
#include "wireless.h"
#include "usb_main.h"
#include "indicators/board.h"
#include "indicators/wls_indicator.h"

typedef union {
    uint32_t raw;
    struct {
        uint8_t flag : 1;
        uint8_t devs : 3;
        uint8_t _reserved1 : 4;
        uint8_t _reserved2;
        uint8_t last_btdevs : 3;
        uint8_t dir_flag : 1;
        uint8_t _reserved3 : 1;
        uint8_t is_mac_mode : 1;
        uint8_t swap_lalt_lgui : 1;
        uint8_t swap_ralt_rgui : 1;
    };
} user_config_t;

user_config_t user_config;

// Helper functions for reading/writing user config from EEPROM
void user_config_read(void) {
    user_config.raw = eeconfig_read_user();
}

void user_config_write(void) {
    eeconfig_update_user(user_config.raw);
}

enum layers {
    BASE = 0,
    MAC_FN,
    WIN_FN,
    XTRA,
};

enum custom_keycodes {
    SYS_TOG = SAFE_RANGE,     // Toggle Windows/Mac mode
    KC_SIRI,                  // Activate Siri (Mac)
    KC_GAME,                   // Toggle gaming mode (WASD → arrows)
    FN_LAYER,                 // Dynamic function layer switch
    FN_STAT,                  // Fn + RCtrl: keyboard status overlay
    FN_HELP,                  // Fn + RAlt: shortcut help overlay
    MS_RAMP,                  // Ramped mouse speed (slow → medium → fast)
    KB_LOCK,                  // Transport lock (unlock with Konami Code)
};

#define _______ KC_TRNS

// clang-format off
const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    [BASE] = LAYOUT( /* Base */
        KC_ESC,   KC_F1,    KC_F2,    KC_F3,    KC_F4,    KC_F5,    KC_F6,    KC_F7,    KC_F8,    KC_F9,    KC_F10,   KC_F11,   KC_F12,   KC_DEL,   KC_MUTE,
        KC_GRV,   KC_1,     KC_2,     KC_3,     KC_4,     KC_5,     KC_6,     KC_7,     KC_8,     KC_9,     KC_0,     KC_MINS,  KC_EQL,   KC_BSPC,  KC_HOME,
        KC_TAB,   KC_Q,     KC_W,     KC_E,     KC_R,     KC_T,     KC_Y,     KC_U,     KC_I,     KC_O,     KC_P,     KC_LBRC,  KC_RBRC,            KC_PGUP,
        KC_CAPS,  KC_A,     KC_S,     KC_D,     KC_F,     KC_G,     KC_H,     KC_J,     KC_K,     KC_L,     KC_SCLN,  KC_QUOT,  KC_BSLS,  KC_ENT,   KC_PGDN,
        KC_LSFT,  KC_NUBS,  KC_Z,     KC_X,     KC_C,     KC_V,     KC_B,     KC_N,     KC_M,     KC_COMM,  KC_DOT,   KC_SLSH,  KC_RSFT,  KC_UP,    KC_END,
        KC_LCTL,  KC_LGUI,  KC_LALT,                      KC_SPC,                                 KC_RALT,  FN_LAYER, KC_RCTL,  KC_LEFT,  KC_DOWN,  KC_RGHT),

    [MAC_FN] = LAYOUT( /* Mac Function */
        KB_LOCK,  KC_BRID,  KC_BRIU,  KC_MCTL,  KC_SIRI,  _______,  KC_MPRV,  KC_MPLY,  KC_MNXT,  _______,  _______,  _______,  _______,  _______,  RM_TOGG,
        _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  RM_PREV,
        _______,  MS_WHLU,  MS_UP,    MS_WHLD,  MS_BTN3,  _______,  _______,  _______,  KC_INS,   _______,  KC_PSCR,  _______,  _______,            RM_SPDU,
        SYS_TOG,  MS_LEFT,  MS_DOWN,  MS_RGHT,  MS_BTN2,  KC_GAME,  KC_USB,   KC_BT1,   KC_BT2,   KC_BT3,   KC_BT4,   KC_BT5,   KC_2G4,   _______,  RM_SPDD,
        MS_RAMP,  _______,  _______,  _______,  KC_CALC,  _______,  _______,  NK_TOGG,  _______,  _______,  _______,  _______,  _______,  RM_VALU,  RM_NEXT,
        _______,  _______,  _______,                      MS_BTN1,                                FN_HELP,  _______,  FN_STAT,  RM_SATD,  RM_VALD,  RM_SATU),

    [WIN_FN] = LAYOUT( /* Windows Function */
        KB_LOCK,  KC_MYCM,  KC_MAIL,  KC_WSCH,  KC_WHOM,  KC_MSEL,  KC_MPLY,  KC_MPRV,  KC_MNXT,  _______,  _______,  _______,  _______,  _______,  RM_TOGG,
        _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  RM_PREV,
        _______,  MS_WHLU,  MS_UP,    MS_WHLD,  MS_BTN3,  _______,  _______,  _______,  KC_INS,   _______,  KC_PSCR,  _______,  _______,            RM_SPDU,
        SYS_TOG,  MS_LEFT,  MS_DOWN,  MS_RGHT,  MS_BTN2,  KC_GAME,  KC_USB,   KC_BT1,   KC_BT2,   KC_BT3,   KC_BT4,   KC_BT5,   KC_2G4,   _______,  RM_SPDD,
        MS_RAMP,  _______,  _______,  _______,  KC_CALC,  _______,  _______,  NK_TOGG,  _______,  _______,  _______,  _______,  _______,  RM_VALU,  RM_NEXT,
        _______,  GU_TOGG,  _______,                      MS_BTN1,                                FN_HELP,  _______,  FN_STAT,  RM_SATD,  RM_VALD,  RM_SATU),

    [XTRA] = LAYOUT( /* Extra */
        QK_BOOT,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  EE_CLR,   _______,
        _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,
        _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,            _______,
        _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,
        _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,
        _______,  _______,  _______,                      _______,                                _______,  _______,  _______,  _______,  _______,  _______)
};

// ============================================================================
// KEYMAP STATE VARIABLES
// ============================================================================

/* Fn overlay modes — computed from held modifier keys. */
enum {
    OVERLAY_NONE   = 0,
    OVERLAY_STATUS = 1,  /* Fn + RCtrl */
    OVERLAY_HELP   = 2,  /* Fn + RAlt */
    OVERLAY_DANGER = 3,  /* Fn + RCtrl + RAlt */
};

static bool    fn_stat_held = false;
static bool    fn_help_held = false;
static uint8_t overlay      = OVERLAY_NONE;

static void update_overlay(void) {
    overlay = fn_stat_held | (fn_help_held << 1);

    if (overlay == OVERLAY_DANGER)
        layer_on(XTRA);
    else
        layer_off(XTRA);

    if (overlay != OVERLAY_NONE)
        indicators_show_layer();
    else
        indicators_hide_layer();

    rk_bat_req_flag = (overlay == OVERLAY_STATUS);
}

/* Transport lock — blocks all output until the Konami Code is entered.
 * Sequence: ↑ ↑ ↓ ↓ ← → ← →  */
bool           kb_locked       = false;
static uint8_t unlock_pos      = 0;
static uint8_t kb_lock_saved_v    = 0;
static uint8_t kb_lock_saved_devs = DEVS_USB;
static const uint16_t unlock_seq[] = {
    KC_UP, KC_UP, KC_DOWN, KC_DOWN,
    KC_LEFT, KC_RIGHT, KC_LEFT, KC_RIGHT,
};
#define UNLOCK_SEQ_LEN (sizeof(unlock_seq) / sizeof(unlock_seq[0]))

/* Ramped mouse speed: steps through ACL1 → ACL2 while held.
 * Resets to ACL1 whenever all movement keys are released. */
#define MS_RAMP_STEP_MS 300
static bool     ms_ramp_active  = false;
static uint32_t ms_ramp_timer   = 0;
static uint8_t  ms_ramp_level   = 0;
static uint8_t  ms_move_held    = 0;  /* bitmask of active movement keys */

#ifdef ENCODER_MAP_ENABLE
const uint16_t PROGMEM encoder_map[][NUM_ENCODERS][NUM_DIRECTIONS] = {
    [BASE]   = {ENCODER_CCW_CW(KC_VOLD, KC_VOLU)},
    [MAC_FN] = {ENCODER_CCW_CW(RM_HUED, RM_HUEU)},
    [WIN_FN] = {ENCODER_CCW_CW(RM_HUED, RM_HUEU)},
    [XTRA]   = {ENCODER_CCW_CW(_______, _______)},
};
#endif
// clang-format on

// Simple user functions that can be overridden for keymap-specific behavior
bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    /* Transport lock — block everything, track unlock sequence. */
    if (kb_locked) {
        if (record->event.pressed) {
            if (keycode == unlock_seq[unlock_pos]) {
                unlock_pos++;
                if (unlock_pos >= UNLOCK_SEQ_LEN) {
                    kb_locked  = false;
                    unlock_pos = 0;
                    /* Restore brightness and wireless connection.
                     * matrix_scan_kb auto-re-enables the engine. */
                    board_set_user_val(kb_lock_saved_v);
                    /* Reconnect USB bus only if restoring USB mode.
                     * The driver was kept running during lock — just
                     * toggling the pull-up gives a clean reconnect. */
                    if (kb_lock_saved_devs == DEVS_USB) {
                        usb_power_connect();
                        usbConnectBus(&USBD1);
                    }
                    /* Restore the saved wireless/USB profile. */
                    wireless_devs_change(!kb_lock_saved_devs,
                                         kb_lock_saved_devs, false);
                    /* Unlock feedback: brief green flash on arrow cluster. */
                    indicator_set(3, (rgb_t){0x00, 0xFF, 0x00}, 200, 2);  /* LEFT */
                    indicator_set(4, (rgb_t){0x00, 0xFF, 0x00}, 200, 2);  /* DOWN */
                    indicator_set(5, (rgb_t){0x00, 0xFF, 0x00}, 200, 2);  /* RIGHT */
                    indicator_set(65, (rgb_t){0x00, 0xFF, 0x00}, 200, 2); /* UP */
                }
            } else {
                unlock_pos = (keycode == unlock_seq[0]) ? 1 : 0;
            }
        }
        return false;
    }

    /* Danger layer: block all keys except the dangerous actions and the
     * modifier keys needed to exit the layer. */
    if (layer_state_is(XTRA)) {
        switch (keycode) {
            case QK_BOOT:
            case EE_CLR:
            case FN_LAYER:
            case FN_STAT:
            case FN_HELP:
                break;
            default:
                return false;
        }
    }

    switch (keycode) {
        case KB_LOCK:
            if (record->event.pressed) {
                /* Lock immediately so nothing in the flush loop can
                 * start new indicators or connection attempts. */
                kb_lock_saved_devs = wireless_get_current_devs();
                wls_indicator_cancel_all();
                kb_locked = true;
                /* Tell the module to stop BT/2.4G. */
                md_send_devctrl(MD_SND_CMD_DEVCTRL_USB);
                while (smsg_is_busy()) wireless_task();
                /* Disconnect USB bus (disable D+ pull-up) so the host
                 * doesn't see the device.  Keep the USB driver running
                 * — stopping it loses clock state on WB32, and
                 * restart_usb_driver can't fully recover it.  Just
                 * toggling the pull-up is a clean disconnect/reconnect
                 * that the host handles reliably. */
                usbDisconnectBus(&USBD1);
                usb_power_disconnect();
                unlock_pos = 0;
                /* Force all layers off and clear held state so the Fn
                 * layer doesn't stay active (its release will be blocked). */
                layer_off(MAC_FN);
                layer_off(WIN_FN);
                fn_stat_held = false;
                fn_help_held = false;
                update_overlay();
                clear_keyboard();
                /* Lock feedback: brief red flash on arrow cluster, then LEDs off. */
                indicator_set(3, (rgb_t){0xFF, 0x00, 0x00}, 200, 2);  /* LEFT */
                indicator_set(4, (rgb_t){0xFF, 0x00, 0x00}, 200, 2);  /* DOWN */
                indicator_set(5, (rgb_t){0xFF, 0x00, 0x00}, 200, 2);  /* RIGHT */
                indicator_set(65, (rgb_t){0xFF, 0x00, 0x00}, 200, 2); /* UP */
                /* Save brightness and fade board LEDs to black.
                 * The frame callback auto-disables the engine once all
                 * faders reach zero. */
                kb_lock_saved_v = board_get_user_val();
                board_set_user_val(0);
            }
            return false;

        case MS_UP:
        case MS_DOWN:
        case MS_LEFT:
        case MS_RGHT: {
            uint8_t bit = 1 << (keycode - MS_UP);
            if (record->event.pressed) {
                if (!ms_move_held && ms_ramp_active) {
                    /* First movement key after idle — reset ramp. */
                    if (ms_ramp_level != 0) {
                        mousekey_off(MS_ACL2);
                        mousekey_on(MS_ACL1);
                        mousekey_send();
                        ms_ramp_level = 0;
                    }
                    ms_ramp_timer = timer_read32();
                }
                ms_move_held |= bit;
            } else {
                ms_move_held &= ~bit;
                if (!ms_move_held && ms_ramp_active && ms_ramp_level != 0) {
                    /* All movement released — reset to ACL1 for next move. */
                    mousekey_off(MS_ACL2);
                    mousekey_on(MS_ACL1);
                    mousekey_send();
                    ms_ramp_level = 0;
                }
            }
            return true;  /* let QMK handle the actual movement */
        }

        case MS_RAMP:
            if (record->event.pressed) {
                ms_ramp_active = true;
                ms_ramp_timer  = timer_read();
                ms_ramp_level  = 0;
                mousekey_on(MS_ACL1);
                mousekey_send();
            } else {
                ms_ramp_active = false;
                ms_ramp_level  = 0;
                mousekey_off(MS_ACL1);
                mousekey_off(MS_ACL2);
                mousekey_send();
            }
            return false;

        case SYS_TOG:
            if (record->event.pressed) {
                user_config.is_mac_mode = !user_config.is_mac_mode;
                if (user_config.is_mac_mode) {
                    indicator_set(52, (rgb_t){0x00, 0xFF, 0x00}, 250, 3);  // green = Mac
                    keymap_config.swap_lalt_lgui = true;
                    keymap_config.swap_ralt_rgui = true;
                } else {
                    indicator_set(52, (rgb_t){0xFF, 0x00, 0x00}, 250, 3);  // red = Win
                    keymap_config.swap_lalt_lgui = false;
                    keymap_config.swap_ralt_rgui = false;
                }
                user_config_write();
            }
            return false;

        case NK_TOGG:
            if (record->event.pressed) {
                // nkro hasn't been toggled yet, so !nkro is the state after toggle
                if (!keymap_config.nkro) {
                    indicator_set(71, (rgb_t){0x00, 0xFF, 0x00}, 250, 3);  // green = NKRO on
                } else {
                    indicator_set(71, (rgb_t){0xFF, 0x00, 0x00}, 250, 3);  // red = NKRO off
                }
            }
            return true;

        case GU_TOGG:
            if (user_config.is_mac_mode) return false;
            if (record->event.pressed) {
                // no_gui hasn't been toggled yet, so !no_gui is the state after toggle
                if (keymap_config.no_gui) {
                    indicator_set(80, (rgb_t){0x00, 0xFF, 0x00}, 250, 3);  // green = Win key active
                } else {
                    indicator_set(80, (rgb_t){0xFF, 0x00, 0x00}, 250, 3);  // red = Win key locked
                }
            }
            return true;

        case KC_SIRI:
            if (record->event.pressed) {
                register_code(KC_LCMD);
                register_code(KC_SPC);
                wait_ms(20);
            } else {
                unregister_code(KC_SPC);
                unregister_code(KC_LCMD);
            }
            return false;

        case KC_GAME:
            if (record->event.pressed) {
                user_config.dir_flag = !user_config.dir_flag;
                if (user_config.dir_flag) {
                    indicator_set(57, (rgb_t){0x00, 0xFF, 0x00}, 250, 3);  // green = on
                } else {
                    indicator_set(57, (rgb_t){0xFF, 0x00, 0x00}, 250, 3);  // red = off
                }
                user_config_write();
            }
            return false;

        // ============================================================================
        // GAMING MODE: WASD → Arrow keys when dir_flag is active
        // ============================================================================
        case KC_A:
            if (user_config.dir_flag) {
                if (record->event.pressed) {
                    register_code16(KC_LEFT);
                } else {
                    unregister_code16(KC_LEFT);
                }
                return false;
            }
            return true;

        case KC_S:
            if (user_config.dir_flag) {
                if (record->event.pressed) {
                    register_code16(KC_DOWN);
                } else {
                    unregister_code16(KC_DOWN);
                }
                return false;
            }
            return true;

        case KC_D:
            if (user_config.dir_flag) {
                if (record->event.pressed) {
                    register_code16(KC_RGHT);
                } else {
                    unregister_code16(KC_RGHT);
                }
                return false;
            }
            return true;

        case KC_W:
            if (user_config.dir_flag) {
                if (record->event.pressed) {
                    register_code16(KC_UP);
                } else {
                    unregister_code16(KC_UP);
                }
                return false;
            }
            return true;

        case KC_RGUI:
            if (user_config.swap_lalt_lgui) {
                if (record->event.pressed) {
                    register_code16(KC_LEFT_GUI);
                } else {
                    unregister_code16(KC_LEFT_GUI);
                }
                return false;
            }
            return true;

        case KC_RALT:
            if (user_config.swap_ralt_rgui) {
                if (record->event.pressed) {
                    register_code16(KC_LEFT_ALT);
                } else {
                    unregister_code16(KC_LEFT_ALT);
                }
                return false;
            }
            return true;

        case FN_LAYER:
            if (record->event.pressed) {
                if (user_config.is_mac_mode)
                    layer_on(MAC_FN);
                else
                    layer_on(WIN_FN);
            } else {
                layer_off(MAC_FN);
                layer_off(WIN_FN);
                fn_stat_held = false;
                fn_help_held = false;
                update_overlay();
            }
            return false;

        case FN_STAT:
            fn_stat_held = record->event.pressed;
            update_overlay();
            return false;

        case FN_HELP:
            fn_help_held = record->event.pressed;
            update_overlay();
            return false;
    }

    return true;
}

void matrix_scan_user(void) {
    if (ms_ramp_active && ms_ramp_level == 0 &&
        timer_elapsed32(ms_ramp_timer) > MS_RAMP_STEP_MS) {
        mousekey_off(MS_ACL1);
        mousekey_on(MS_ACL2);
        mousekey_send();
        ms_ramp_level = 1;
    }
}

void keyboard_post_init_user(void) {
    user_config_read();

    /* Restore Mac/Win key swapping from stored state. */
    if (user_config.is_mac_mode) {
        keymap_config.swap_lalt_lgui = true;
        keymap_config.swap_ralt_rgui = true;
    } else {
        keymap_config.swap_lalt_lgui = false;
        keymap_config.swap_ralt_rgui = false;
    }

    /* Win Lock always starts disabled. */
    keymap_config.no_gui = false;

}

/* XTRA layer indicators — persistent (interval=0) indicators that
 * suppress the Fn layer overlay via any_hs_active and fade properly. */
#define XTRA_LED_BOOT 23  /* ESC position */
#define XTRA_LED_EECLR 10 /* DEL position */

layer_state_t layer_state_set_user(layer_state_t state) {
    if (layer_state_cmp(state, XTRA)) {
        /* Entering XTRA: set persistent red indicators for dangerous keys. */
        indicator_set(XTRA_LED_BOOT,  (rgb_t){0xFF, 0x00, 0x00}, 0, 1);
        indicator_set(XTRA_LED_EECLR, (rgb_t){0xFF, 0x00, 0x00}, 0, 1);
    } else {
        /* Leaving XTRA: fade out by setting times=0. */
        for (int i = 0; i < INDICATOR_COUNT; i++) {
            if (indicators[i].active && indicators[i].interval == 0 &&
                (indicators[i].fader->led == XTRA_LED_BOOT ||
                 indicators[i].fader->led == XTRA_LED_EECLR)) {
                indicators[i].times = 0;
            }
        }
    }
    return state;
}

bool reset_settings_user(void) {
    user_config.is_mac_mode = false;
    user_config.dir_flag = false;

    user_config.swap_lalt_lgui = false;
    user_config.swap_ralt_rgui = false;
    user_config_write();

    return true;
}

// ============================================================================
// FN OVERLAY INDICATORS
// ============================================================================

/* Fn layer colors: internal (keyboard-side) vs host (forwarded to PC). */
#define FN_CLR_INTERNAL 0x00, 0xFF, 0xFF  /* cyan: keyboard-internal actions */
#define FN_CLR_HOST     0xFF, 0x00, 0xFF  /* magenta: forwarded to host */
#define FN_CLR_MOUSE    0xFF, 0xFF, 0x00  /* yellow: mouse keys */
#define FN_CLR_ON       0x00, 0xFF, 0x00  /* green: toggle is ON */
#define FN_CLR_OFF      0xFF, 0x00, 0x00  /* red: toggle is OFF */

static void fn_set(uint8_t led, uint8_t r, uint8_t g, uint8_t b) {
    indicators_set_layer_key(led, (rgb_t){r, g, b});
}

static void fn_toggle(uint8_t led, bool state) {
    if (state) fn_set(led, FN_CLR_ON);
    else       fn_set(led, FN_CLR_OFF);
}

/* Status overlay (Fn + RCtrl): shows toggle states + active device. */
static void fn_overlay_status(void) {
    fn_toggle(57, user_config.dir_flag);          /* game mode */
    fn_toggle(71, keymap_config.nkro);            /* NKRO */
    fn_toggle(52, user_config.is_mac_mode);       /* Mac/Win (Caps) */
    if (!user_config.is_mac_mode) {
        fn_toggle(80, !keymap_config.no_gui);     /* Win Lock (Win only) */
    }

    /* Highlight the active connection device using its indicator color. */
    switch (wireless_get_current_devs()) {
        case DEVS_BT1: fn_set(LED_INDEX_BT1, COLOR_BT1); break;
        case DEVS_BT2: fn_set(LED_INDEX_BT2, COLOR_BT2); break;
        case DEVS_BT3: fn_set(LED_INDEX_BT3, COLOR_BT3); break;
        case DEVS_BT4: fn_set(LED_INDEX_BT4, COLOR_BT4); break;
        case DEVS_BT5: fn_set(LED_INDEX_BT5, COLOR_BT5); break;
        case DEVS_2G4: fn_set(LED_INDEX_2G4, COLOR_2G4); break;
        case DEVS_USB: fn_set(LED_INDEX_USB, COLOR_USB); break;
        default: break;
    }

    /* Battery bar is handled by rk_bat_req_flag → bat_query system. */
}

/* Help overlay (Fn + RAlt): shows all available Fn shortcuts. */
static void fn_overlay_help(void) {
    /* Row 0: lock + Mac/Win-specific top row */
    fn_set(23, FN_CLR_INTERNAL);  /* KB_LOCK (Esc) */
    if (user_config.is_mac_mode) {
        fn_set(22, FN_CLR_HOST);      /* brightness down */
        fn_set(21, FN_CLR_HOST);      /* brightness up */
        fn_set(20, FN_CLR_HOST);      /* mission control */
        fn_set(19, FN_CLR_HOST);      /* Siri */
        fn_set(17, FN_CLR_HOST);      /* prev */
        fn_set(16, FN_CLR_HOST);      /* play/pause */
        fn_set(15, FN_CLR_HOST);      /* next */
    } else {
        fn_set(22, FN_CLR_HOST);      /* my computer */
        fn_set(21, FN_CLR_HOST);      /* mail */
        fn_set(20, FN_CLR_HOST);      /* web search */
        fn_set(19, FN_CLR_HOST);      /* web home */
        fn_set(18, FN_CLR_HOST);      /* media select */
        fn_set(17, FN_CLR_HOST);      /* play */
        fn_set(16, FN_CLR_HOST);      /* prev */
        fn_set(15, FN_CLR_HOST);      /* next */
    }

    /* Row 1 */
    fn_set(9,  FN_CLR_INTERNAL);  /* RM_PREV */

    /* Row 2: mouse + system */
    fn_set(50, FN_CLR_MOUSE);     /* MS_WHLU (Q) */
    fn_set(49, FN_CLR_MOUSE);     /* MS_UP (W) */
    fn_set(48, FN_CLR_MOUSE);     /* MS_WHLD (E) */
    fn_set(47, FN_CLR_MOUSE);     /* MS_BTN3 (R) */
    fn_set(43, FN_CLR_HOST);      /* Insert (I) */
    fn_set(41, FN_CLR_HOST);      /* Print Screen (P) */
    fn_set(8,  FN_CLR_INTERNAL);  /* RM_SPDU */

    /* Row 3: mouse + connectivity */
    fn_set(53, FN_CLR_MOUSE);     /* MS_LEFT (A) */
    fn_set(54, FN_CLR_MOUSE);     /* MS_DOWN (S) */
    fn_set(55, FN_CLR_MOUSE);     /* MS_RGHT (D) */
    fn_set(56, FN_CLR_MOUSE);     /* MS_BTN2 (F) */
    fn_set(57, FN_CLR_INTERNAL);  /* KC_GAME (game mode, G) */
    fn_set(58, FN_CLR_INTERNAL);  /* USB (H) */
    fn_set(59, FN_CLR_INTERNAL);  /* BT1 (J) */
    fn_set(60, FN_CLR_INTERNAL);  /* BT2 (K) */
    fn_set(61, FN_CLR_INTERNAL);  /* BT3 (L) */
    fn_set(62, FN_CLR_INTERNAL);  /* BT4 (;) */
    fn_set(63, FN_CLR_INTERNAL);  /* BT5 (') */
    fn_set(64, FN_CLR_INTERNAL);  /* 2.4G (\) */
    fn_set(7,  FN_CLR_INTERNAL);  /* RM_SPDD */

    /* Row 4 */
    fn_set(78, FN_CLR_MOUSE);     /* MS_ACL2 fast (LShift) */
    fn_set(74, FN_CLR_HOST);      /* Calculator (C) */
    fn_set(71, FN_CLR_INTERNAL);  /* NK_TOGG (N) */
    fn_set(65, FN_CLR_INTERNAL);  /* RM_VALU */
    fn_set(6,  FN_CLR_INTERNAL);  /* RM_NEXT */

    /* Row 5 */
    fn_set(52, FN_CLR_INTERNAL);  /* SYS_TOG (Caps) */
    fn_set(82, FN_CLR_MOUSE);     /* MS_BTN1 left click (Space) */
    if (!user_config.is_mac_mode) {
        fn_set(80, FN_CLR_INTERNAL);  /* GU_TOGG (Win only) */
    }
    fn_set(0,  FN_CLR_INTERNAL);  /* FN_HELP (self) */
    fn_set(2,  FN_CLR_INTERNAL);  /* FN_STAT */
    fn_set(3,  FN_CLR_INTERNAL);  /* RM_SATD */
    fn_set(4,  FN_CLR_INTERNAL);  /* RM_VALD */
    fn_set(5,  FN_CLR_INTERNAL);  /* RM_SATU */
}

bool rgb_matrix_indicators_advanced_user(uint8_t led_min, uint8_t led_max) {
    if (overlay == OVERLAY_NONE || overlay == OVERLAY_DANGER)
        return true;

    /* Clear all overlay targets, then repaint the active overlay.
     * fader_set() is side-effect-free so the clear→set within a single
     * frame is invisible to fader_update() — no fade restart. */
    indicators_clear_layer();
    switch (overlay) {
        case OVERLAY_STATUS: fn_overlay_status(); break;
        case OVERLAY_HELP:   fn_overlay_help();   break;
    }
    return true;
}

/* DIP switch middle position = USB power only (neither pin active).
 * Read by the battery indicator to hide the "fully charged" LED. */
bool dip_usb_only = false;

bool dip_switch_update_mask_user(uint32_t state) {
    bool up   = state & (1UL << 0);
    bool down = state & (1UL << 1);
    dip_usb_only = !up && !down;
    return true;
}
