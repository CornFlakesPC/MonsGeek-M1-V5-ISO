// Copyright 2024 yangzheng20003 (@yangzheng20003)
// SPDX-License-Identifier: GPL-2.0-or-later
//
// M1 V5 UK Default Keymap
// Features:
// - Windows/Mac system toggle with smart key swapping
// - Gaming mode (WASD → arrow keys)
// - RGB recording and playback
// - Control app mode (Right Ctrl → App key)
// - Mac-specific Siri activation

#include QMK_KEYBOARD_H
#include "rgb_record/rgb_record.h"
#include "config.h"
#ifdef WIRELESS_ENABLE
#include "wireless.h"
#endif

// RGB record variables
static uint32_t rec_time;
static bool no_record_fg;
HSV start_hsv;
RGB rgb_test_open;

extern void record_rgbmatrix_increase(uint8_t *last_mode);
void rgb_matrix_hs_set_remain_time(uint8_t index, uint8_t remain_time);

// External typedef and variable declarations
typedef union {
    uint32_t raw;
    struct {
        uint8_t flag : 1;
        uint8_t devs : 3;
        uint8_t record_channel : 4;
        uint8_t record_last_mode;
        uint8_t last_btdevs : 3;
        uint8_t dir_flag : 1;
        uint8_t _reserved : 1;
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
    // System and user preference keycodes
    SYS_TOG = SAFE_RANGE,  // Toggle Windows/Mac mode
    RL_MOD,                   // Cycle RGB lighting modes
    HS_SIRI,                  // Activate Siri (Mac)

    // RGB recording and playback
    RP_P0,                    // RGB pattern slot 0
    RP_P1,                    // RGB pattern slot 1
    RP_P2,                    // RGB pattern slot 2
    RP_END,                   // Start/stop recording

    // Gaming and accessibility
    HS_DIR,                   // Toggle gaming mode (WASD → arrows)

    // Fn sub-modes (while Fn is held)
    FN_LAYER,                 // Dynamic function layer switch
    FN_STAT,                  // Fn + RCtrl: keyboard status overlay
    FN_HELP,                  // Fn + RAlt: shortcut help overlay
};

#define _______ KC_TRNS
#define ________ HS_BLACK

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
        _______,  KC_BRID,  KC_BRIU,  KC_MCTL,  HS_SIRI,  _______,  _______,  KC_MPRV,  KC_MPLY,  KC_MNXT,  KC_MUTE,  KC_VOLD,  KC_VOLU,  _______,  RM_TOGG,
        _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  RM_PREV,
        _______,  KC_BT1,   KC_BT2,   KC_BT3,   KC_BT4,   KC_BT5,   KC_2G4,   KC_USB,   KC_INS,   _______,  KC_PSCR,  _______,  _______,            RM_SPDU,
        _______,  _______,  _______,  _______,  _______,  HS_DIR,   _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  RM_SPDD,
        _______,  _______,  _______,  _______,  KC_CALC,  _______,  _______,  NK_TOGG,  KC_MUTE,  _______,  _______,  _______,  _______,  RM_VALU,  RM_NEXT,
        _______,  _______,  SYS_TOG,                      _______,                                FN_HELP,  _______,  FN_STAT,  RM_SATD,  RM_VALD,  RM_SATU),

    [WIN_FN] = LAYOUT( /* Windows Function */
        _______,  KC_MYCM,  KC_MAIL,  KC_WSCH,  KC_WHOM,  KC_MSEL,  KC_MPLY,  KC_MPRV,  KC_MNXT,  _______,  _______,  _______,  _______,  _______,  RM_TOGG,
        _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  RM_PREV,
        _______,  KC_BT1,   KC_BT2,   KC_BT3,   KC_BT4,   KC_BT5,   KC_2G4,   KC_USB,   KC_INS,   _______,  KC_PSCR,  _______,  _______,            RM_SPDU,
        _______,  _______,  _______,  _______,  _______,  HS_DIR,   _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  RM_SPDD,
        _______,  _______,  _______,  _______,  KC_CALC,  _______,  _______,  NK_TOGG,  KC_MUTE,  _______,  _______,  _______,  _______,  RM_VALU,  RM_NEXT,
        _______,  GU_TOGG,  SYS_TOG,                      _______,                                FN_HELP,  _______,  FN_STAT,  RM_SATD,  RM_VALD,  RM_SATU),

    [XTRA] = LAYOUT( /* Extra */
        QK_BOOT,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  EE_CLR,   _______,
        _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,
        _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,            _______,
        _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,
        _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,
        _______,  _______,  _______,                      _______,                                _______,  _______,  _______,  _______,  _______,  _______)

};

const uint16_t PROGMEM rgbrec_default_effects[RGBREC_CHANNEL_NUM][MATRIX_ROWS][MATRIX_COLS] = {
    [0] = LAYOUT(
       HS_GREEN, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________,
       ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________,
       ________, ________, HS_GREEN, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________,           ________,
       ________, HS_GREEN, HS_GREEN, HS_GREEN, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________,
       ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, HS_GREEN, ________,
       ________, ________, ________,                     ________,                               ________, ________, ________, HS_GREEN, HS_GREEN, HS_GREEN),

    [1] = LAYOUT(
       ________, HS_RED,   HS_RED,   HS_RED,   ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________,
       ________, HS_RED,   HS_RED,   HS_RED,   HS_RED,   HS_RED,   ________, ________, ________, ________, ________, ________, ________, ________, ________,
       HS_RED,   HS_RED,   HS_RED,   HS_RED,   HS_RED,   ________, ________, ________, ________, ________, ________, ________, ________,           ________,
       ________, HS_RED,   HS_RED,   HS_RED,   ________, HS_RED,   ________, ________, ________, ________, ________, ________, ________, ________, ________,
       HS_RED,   ________, ________, ________, ________, HS_RED,   ________, ________, ________, ________, ________, ________, ________, ________, ________,
       HS_RED,   ________, HS_RED,                       ________,                               ________, ________, ________, ________, ________, ________),

    [2] = LAYOUT(
       HS_BLUE,  ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________, ________,
       ________, HS_BLUE,  HS_BLUE,  HS_BLUE,  HS_BLUE,  HS_BLUE,  HS_BLUE,  HS_BLUE,  ________, ________, ________, ________, ________, ________, ________,
       ________, HS_BLUE,  HS_BLUE,  HS_BLUE,  HS_BLUE,  HS_BLUE,  ________, ________, ________, ________, ________, ________, ________,           ________,
       ________, HS_BLUE,  HS_BLUE,  HS_BLUE,  HS_BLUE,  HS_BLUE,  ________, ________, ________, ________, ________, ________, ________, ________, ________,
       ________, ________, ________, HS_BLUE,  HS_BLUE,  ________, ________, ________, ________, ________, ________, ________, ________, ________, ________,
       ________, ________, ________,                     ________,                               ________, ________, ________, ________, ________, ________),
};

// ============================================================================
// KEYMAP STATE VARIABLES
// ============================================================================

static bool fn_stat_held = false;  // Fn + RCtrl: status overlay
static bool fn_help_held = false;  // Fn + RAlt: help overlay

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

    if (rgbrec_is_started()) {
        switch (keycode) {
            case RP_P0:
            case RP_P1:
            case RP_P2:
            case RP_END:
            case RM_NEXT:
            case RM_PREV:
                break;
            default:
                if (!IS_QK_MOMENTARY(keycode) && record->event.pressed) {
                    rgbrec_register_record(keycode, record);
                }
                return false;
        }
    }

    switch (keycode) {
        case SYS_TOG:
            if (record->event.pressed) {
                user_config.is_mac_mode = !user_config.is_mac_mode;
                if (user_config.is_mac_mode) {
                    rgb_matrix_hs_indicator_set(81, (RGB){0x00, 0xFF, 0x00}, 250, 3);  // green = Mac
                    keymap_config.swap_lalt_lgui = true;
                    keymap_config.swap_ralt_rgui = true;
                } else {
                    rgb_matrix_hs_indicator_set(81, (RGB){0xFF, 0x00, 0x00}, 250, 3);  // red = Win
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
                    rgb_matrix_hs_indicator_set(71, (RGB){0x00, 0xFF, 0x00}, 250, 3);  // green = NKRO on
                } else {
                    rgb_matrix_hs_indicator_set(71, (RGB){0xFF, 0x00, 0x00}, 250, 3);  // red = NKRO off
                }
            }
            return true;

        case GU_TOGG:
            if (user_config.is_mac_mode) return false;
            if (record->event.pressed) {
                // no_gui hasn't been toggled yet, so !no_gui is the state after toggle
                if (keymap_config.no_gui) {
                    rgb_matrix_hs_indicator_set(80, (RGB){0x00, 0xFF, 0x00}, 250, 3);  // green = Win key active
                } else {
                    rgb_matrix_hs_indicator_set(80, (RGB){0xFF, 0x00, 0x00}, 250, 3);  // red = Win key locked
                }
            }
            return true;

        case RP_P0:
            if (record->event.pressed) {
                user_config.record_channel = 0;
                rgbrec_read_current_channel(user_config.record_channel);
                rgbrec_end(user_config.record_channel);
                user_config_write();
                rgbrec_show(user_config.record_channel);
            }
            return false;

        case RP_P1:
            if (record->event.pressed) {
                user_config.record_channel = 1;
                rgbrec_read_current_channel(user_config.record_channel);
                rgbrec_end(user_config.record_channel);
                user_config_write();
                rgbrec_show(user_config.record_channel);
            }
            return false;

        case RP_P2:
            if (record->event.pressed) {
                user_config.record_channel = 2;
                rgbrec_read_current_channel(user_config.record_channel);
                rgbrec_end(user_config.record_channel);
                user_config_write();
                rgbrec_show(user_config.record_channel);
            }
            return false;

        case RP_END:
            if (record->event.pressed) {
                if (rgb_matrix_get_mode() != RGB_MATRIX_CUSTOM_RGBR_PLAY) {
                    return false;
                }
                if (!rgbrec_is_started()) {
                    rgbrec_start(user_config.record_channel);
                    no_record_fg = false;
                    rec_time     = timer_read32();
                    rgbrec_set_close_all(HSV_BLACK);
                } else {
                    rec_time = 0;
                    rgbrec_end(user_config.record_channel);
                }
            }
            return false;
        case RM_SATU:
            if (record->event.pressed) {
                record_color_hsv(true);
            }
            return false;
        case RM_SATD:
            if (record->event.pressed) {
                record_color_hsv(false);
            }
            return false;
        case RM_NEXT:
        case RM_PREV:
            if (record->event.pressed) {
                if (rgb_matrix_get_mode() == RGB_MATRIX_CUSTOM_RGBR_PLAY) {
                    if (rgbrec_is_started()) {
                        rgbrec_read_current_channel(user_config.record_channel);
                        rgbrec_end(user_config.record_channel);
                        no_record_fg = false;
                    }
                    if (user_config.record_last_mode != 0xFF)
                        rgb_matrix_mode(user_config.record_last_mode);
                    else
                        rgb_matrix_mode(RGB_MATRIX_DEFAULT_MODE);
                    user_config_write();
                    start_hsv = rgb_matrix_get_hsv();
                    return false;
                }
                if (keycode == RM_NEXT)
                    record_rgbmatrix_increase(&(user_config.record_last_mode));
                else
                    record_rgbmatrix_decrease(&(user_config.record_last_mode));
                user_config_write();
                start_hsv = rgb_matrix_get_hsv();
            }
            return false;

        case RL_MOD:
            if (record->event.pressed) {
                // Cycle through RGB matrix modes
                uint8_t mode = rgb_matrix_get_mode();
                if (mode < RGB_MATRIX_EFFECT_MAX - 1) {
                    rgb_matrix_mode(mode + 1);
                } else {
                    rgb_matrix_mode(1);
                }
            }
            return false;

        case HS_SIRI:
            if (record->event.pressed) {
                register_code(KC_LCMD);
                register_code(KC_SPC);
                wait_ms(20);
            } else {
                unregister_code(KC_SPC);
                unregister_code(KC_LCMD);
            }
            return false;

        case HS_DIR:
            if (record->event.pressed) {
                user_config.dir_flag = !user_config.dir_flag;
                if (user_config.dir_flag) {
                    rgb_matrix_hs_indicator_set(57, (RGB){0x00, 0xFF, 0x00}, 250, 3);  // green = on
                } else {
                    rgb_matrix_hs_indicator_set(57, (RGB){0xFF, 0x00, 0x00}, 250, 3);  // red = off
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
                if (user_config.is_mac_mode) {
                    layer_on(MAC_FN);
                } else {
                    layer_on(WIN_FN);
                }
                /* No overlay on bare Fn — lets the user adjust RGB
                 * settings while seeing the effect in real time. */
            } else {
                layer_off(MAC_FN);
                layer_off(WIN_FN);
                layer_off(XTRA);
                fn_stat_held = false;
                fn_help_held = false;
                rk_bat_req_flag = false;
                indicators_hide_layer();
            }
            return false;

        case FN_STAT:
            fn_stat_held = record->event.pressed;
            rk_bat_req_flag = fn_stat_held;
            if (fn_stat_held && fn_help_held) {
                layer_on(XTRA);
            } else {
                layer_off(XTRA);
            }
            if (fn_stat_held || fn_help_held) {
                indicators_show_layer();
            } else {
                indicators_hide_layer();
            }
            return false;

        case FN_HELP:
            fn_help_held = record->event.pressed;
            if (fn_stat_held && fn_help_held) {
                layer_on(XTRA);
            } else {
                layer_off(XTRA);
            }
            if (fn_stat_held || fn_help_held) {
                indicators_show_layer();
            } else {
                indicators_hide_layer();
            }
            return false;
    }

    return true;
}

void matrix_scan_user(void) {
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

    rgbrec_init(user_config.record_channel);
    start_hsv = rgb_matrix_get_hsv();
}

/* XTRA layer indicators — persistent (interval=0) indicators that
 * suppress the Fn layer overlay via any_hs_active and fade properly. */
#define XTRA_LED_BOOT 23  /* ESC position */
#define XTRA_LED_EECLR 10 /* DEL position */

layer_state_t layer_state_set_user(layer_state_t state) {
    if (layer_state_cmp(state, XTRA)) {
        /* Entering XTRA: set persistent red indicators for dangerous keys. */
        rgb_matrix_hs_indicator_set(XTRA_LED_BOOT,  (RGB){0xFF, 0x00, 0x00}, 0, 1);
        rgb_matrix_hs_indicator_set(XTRA_LED_EECLR, (RGB){0xFF, 0x00, 0x00}, 0, 1);
    } else {
        /* Leaving XTRA: fade out by setting times=0. */
        for (int i = 0; i < HS_RGB_INDICATOR_COUNT; i++) {
            if (hs_rgb_indicators[i].active && hs_rgb_indicators[i].interval == 0 &&
                (hs_rgb_indicators[i].index == XTRA_LED_BOOT ||
                 hs_rgb_indicators[i].index == XTRA_LED_EECLR)) {
                hs_rgb_indicators[i].times = 0;
            }
        }
    }
    return state;
}

bool hs_reset_settings_user(void) {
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

/* Two-tone Fn layer: internal (keyboard-side) vs host (forwarded to PC). */
#define FN_CLR_INTERNAL 0x00, 0xFF, 0xFF  /* cyan: keyboard-internal actions */
#define FN_CLR_HOST     0xFF, 0x00, 0xFF  /* magenta: forwarded to host */
#define FN_CLR_ON       0x00, 0xFF, 0x00  /* green: toggle is ON */
#define FN_CLR_OFF      0xFF, 0x00, 0x00  /* red: toggle is OFF */

#define XTRA_LED_BOOT  23  /* ESC position */
#define XTRA_LED_EECLR 10  /* DEL position */

static void fn_set(uint8_t led, uint8_t r, uint8_t g, uint8_t b) {
    indicators_set_layer_key(led, (RGB){r, g, b});
}

static void fn_toggle(uint8_t led, bool state) {
    if (state) fn_set(led, FN_CLR_ON);
    else       fn_set(led, FN_CLR_OFF);
}

/* Status overlay (Fn + RCtrl): shows toggle states + active device. */
static void fn_overlay_status(void) {
    fn_toggle(57, user_config.dir_flag);          /* game mode */
    fn_toggle(71, keymap_config.nkro);            /* NKRO */
    fn_toggle(81, user_config.is_mac_mode);       /* Mac/Win */
    if (!user_config.is_mac_mode) {
        fn_toggle(80, !keymap_config.no_gui);     /* Win Lock (Win only) */
    }

    /* Highlight the active connection device using its indicator color. */
#ifdef WIRELESS_ENABLE
    switch (wireless_get_current_devs()) {
        case DEVS_BT1: fn_set(HS_RGB_BLINK_INDEX_BT1, HS_COLOR_BT1); break;
        case DEVS_BT2: fn_set(HS_RGB_BLINK_INDEX_BT2, HS_COLOR_BT2); break;
        case DEVS_BT3: fn_set(HS_RGB_BLINK_INDEX_BT3, HS_COLOR_BT3); break;
        case DEVS_BT4: fn_set(HS_RGB_BLINK_INDEX_BT4, HS_COLOR_BT4); break;
        case DEVS_BT5: fn_set(HS_RGB_BLINK_INDEX_BT5, HS_COLOR_BT5); break;
        case DEVS_2G4: fn_set(HS_RGB_BLINK_INDEX_2G4, HS_COLOR_2G4); break;
        case DEVS_USB: fn_set(HS_RGB_BLINK_INDEX_USB, HS_COLOR_USB); break;
        default: break;
    }
#endif

    /* Battery bar is handled by rk_bat_req_flag → bat_query system. */
}

/* Help overlay (Fn + RAlt): shows all available Fn shortcuts. */
static void fn_overlay_help(void) {
    /* Row 0: Mac-specific or Windows-specific top row */
    if (layer_state_is(MAC_FN)) {
        fn_set(22, FN_CLR_HOST);      /* brightness down */
        fn_set(21, FN_CLR_HOST);      /* brightness up */
        fn_set(20, FN_CLR_HOST);      /* mission control */
        fn_set(19, FN_CLR_HOST);      /* Siri */
        fn_set(16, FN_CLR_HOST);      /* prev */
        fn_set(15, FN_CLR_HOST);      /* play/pause */
        fn_set(14, FN_CLR_HOST);      /* next */
        fn_set(13, FN_CLR_HOST);      /* mute */
        fn_set(12, FN_CLR_HOST);      /* vol down */
        fn_set(11, FN_CLR_HOST);      /* vol up */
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

    /* Row 2: connectivity + system */
    fn_set(50, FN_CLR_INTERNAL);  /* BT1 (Q) */
    fn_set(49, FN_CLR_INTERNAL);  /* BT2 (W) */
    fn_set(48, FN_CLR_INTERNAL);  /* BT3 (E) */
    fn_set(47, FN_CLR_INTERNAL);  /* BT4 (R) */
    fn_set(46, FN_CLR_INTERNAL);  /* BT5 (T) */
    fn_set(45, FN_CLR_INTERNAL);  /* 2.4G (Y) */
    fn_set(44, FN_CLR_INTERNAL);  /* USB (U) */
    fn_set(43, FN_CLR_HOST);      /* Insert */
    fn_set(41, FN_CLR_HOST);      /* Print Screen */
    fn_set(8,  FN_CLR_INTERNAL);  /* RM_SPDU */

    /* Row 3 */
    fn_set(57, FN_CLR_INTERNAL);  /* HS_DIR (game mode) */
    fn_set(7,  FN_CLR_INTERNAL);  /* RM_SPDD */

    /* Row 4 */
    fn_set(74, FN_CLR_HOST);      /* Calculator */
    fn_set(71, FN_CLR_INTERNAL);  /* NK_TOGG */
    fn_set(70, FN_CLR_HOST);      /* Mute */
    fn_set(65, FN_CLR_INTERNAL);  /* RM_VALU */
    fn_set(6,  FN_CLR_INTERNAL);  /* RM_NEXT */

    /* Row 5 */
    fn_set(81, FN_CLR_INTERNAL);  /* SYS_TOG */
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
    if (!layer_state_is(MAC_FN) && !layer_state_is(WIN_FN)) {
        return true;
    }

    /* XTRA (danger) layer is handled by persistent indicators in
     * layer_state_set_user — no layer overlay needed here. */
    if (layer_state_is(XTRA)) {
        return true;
    }

    /* Clear targets each frame, then repaint the active overlay.
     * Per-LED interpolation in the frame callback smoothly transitions
     * layer_current toward these targets — handles add, remove, and
     * recolor of individual LEDs without snapping. */
    indicators_clear_layer();

    if (fn_stat_held) {
        fn_overlay_status();
    } else if (fn_help_held) {
        fn_overlay_help();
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
