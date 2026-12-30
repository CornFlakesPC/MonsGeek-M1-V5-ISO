# MonsGeek M1 V5 VIA ISO

[![ISO build](https://github.com/CornFlakesPC/MonsGeek-M1-V5-ISO/actions/workflows/m1-v5-iso.yml/badge.svg?branch=twelho)](https://github.com/CornFlakesPC/MonsGeek-M1-V5-ISO/actions/workflows/m1-v5-iso.yml)
[Builds](https://github.com/CornFlakesPC/MonsGeek-M1-V5-ISO/actions/workflows/m1-v5-iso.yml) · [Test releases](https://github.com/CornFlakesPC/MonsGeek-M1-V5-ISO/releases) · [Anleitung auf Deutsch](M1-V5-ISO.md)

Unofficial QMK builds for the **M1 V5 VIA ISO** with USB ID `342D:E4C2`. The initial build uses [twelho's source at efed3c2](https://github.com/twelho/qmk_firmware/commit/efed3c2aa1a01cafbb184c42be34e0cb71cead36) unchanged. The ISO target is named `m1_v5_uk`. The [first test release](https://github.com/CornFlakesPC/MonsGeek-M1-V5-ISO/releases/tag/m1-v5-iso-test-2-a1e13b63) used 10 ms symmetric eager debouncing. The second test release uses **15 ms asymmetric per-key debouncing** (`asym_eager_defer_pk`). A press registers immediately. Release requires a stable open contact, so very fast taps on the same key can merge. The 5 ms setting in the upstream notes below is historical.

**Experimental.** No hardware validation yet. A successful build does not establish that it fixes duplicate keystrokes over USB or 2.4 GHz. Before flashing, save the VIA layout and obtain the [original ISO firmware](https://www.monsgeek.com/faq/how-to-fix-double-tapping-issue-on-m1-v5-via-keyboard/). Do not use this build for ANSI, TMR or the non-VIA edition. The receiver firmware stays unchanged.

---

# twelho's QMK for Monsgeek M1 V5 VIA (UK ISO)

Custom QMK firmware for the **Monsgeek M1 V5 VIA** wireless mechanical keyboard (WB32FQ95RCT6 MCU, tri-mode BT5.0/2.4GHz/USB). This fork merges the original vendor code as well as improvements from multiple contributors on top of QMK master, then significantly rewrites both the RGB system and the wireless/sleep logic.

The board-specific code lives in [`keyboards/monsgeek/m1_v5/m1_v5_uk/`](keyboards/monsgeek/m1_v5/m1_v5_uk/) and the shared wireless module driver code in [`keyboards/monsgeek/wireless/`](keyboards/monsgeek/wireless/).

## How the Board Works (Now)

The keyboard has three connectivity modes: USB, Bluetooth (5 profiles), and 2.4GHz dongle. An external wireless module handles BT/2.4G and communicates with the main MCU over UART. The MCU manages the RGB LED matrix, key scanning, sleep/wake, and transport switching.

**Layers:** All functionality is accessed through Fn (right of RAlt). Fn+Ctrl shows the current status overlay (active connection profile, NKRO/gaming mode state, Win lock, Win/Mac mode, battery level). Fn+Alt shows the help overlay with color-coded available actions (cyan = keyboard action, purple = host action, yellow = Fn mouse). Fn+Ctrl+Alt activates the danger layer (XTRA) where Esc goes to the bootloader and Del clears the EEPROM. The encoder controls RGB hue while Fn is held (since it has no LED for the help overlay). **RGB can be disabled by pressing the encoder while holding Fn.**

**Indicator system:** Per-LED faders with a 3-priority RGB target stack (status, overlay, indicator). All LED transitions are smoothly animated. Connection indicators blink on the home row keys corresponding to each profile. Board brightness dims automatically when indicators or overlays are active, and stays dimmed when not connected.

**Sleep:** Self-contained state machine (AWAKE, FADING, STOPPED, WAKING). The FADING state is interruptible by key presses. Deep sleep for battery-critical protection re-enters stop mode until cable insertion.

**Transport lock:** Fn+Esc locks the keyboard, disabling all wireless and USB output. Unlock with the Konami code.

## Changes from Vendor Source

Compared to the original vendor code, this fork includes the following changes:

### Wireless / Sleep Stack (greenfield rewrite)

- Replaced the vendor's 4-state `lowpower.c` (NORMAL/PRESLEEP/STOP/WAKEUP) with a new `sleep.c` (AWAKE/FADING/STOPPED/WAKING)
- Eliminated 13+ hook functions (`lpwr_is_allow_*`, `lpwr_*_hook`, `lpwr_*_cb`); replaced with 5 board callbacks
- Sleep fade-down is interruptible: key press during FADING aborts back to AWAKE
- Deep sleep module command queued at fade start, UART flush checked non-blocking (no more `wait_ms(200)`)
- Deep sleep re-enters stop on matrix wake; only cable/USB insertion fully wakes
- Added `sleep_request()` / `sleep_cancel()` API replacing `lpwr_set_timeout_manual()`
- Added typed `wake_source_t` enum (NONE/MATRIX/UART/CABLE/USB) replacing raw integers
- `md_receive_host_cb` (2.4G host suspend/resume) moved from `lowpower.c` to `sleep.c`
- USB disconnect/reconnect handled inside sleep state machine
- `matrix_previous` cleared on wake to prevent ghost key events
- Removed `rgb_enable_bak` pattern; board manages LED state through faders

### UART Protocol

- Fixed NKRO-to-6KRO key removal bug: vendor stopped scanning at first zero slot, causing keys to get stuck after a release (created a hole)
- UART receive loop unthrottled: removed budget bound, MCU drains all available bytes per frame
- BT device change collapsed from 5 switch cases to computed offset with name table lookup
- 2.4G pairing now sends manufacturer/product/VID:PID to the dongle before pairing
- Cleaned up dongle configuration commands: `md_send_manufacturer()`, `md_send_product()`, `md_send_vpid()`
- Fixed RAW HID over UART: `md_send_raw()`, `md_receive_raw_cb()`, `md_raw.c` bridge
- Removed unused receive commands (BAT_LOW, BAT_PWROFF, DONE, RECONNECT, MD_WAKEUP)
- Removed `md_send_fn()` function
- Fixed bit shift bug in `wb32_stop_mode`: `(0x01UL < j)` corrected to `(0x01UL << j)`
- BT device names changed from `PRODUCT " BT1"` to `MANUFACTURER " " PRODUCT " - #1"` format
- Fixed typo: `MD_SNED_PKT_TIMEOUT` renamed to `MD_SEND_PKT_TIMEOUT`

### Connection State and Activity Tracking

- Added `wireless_is_connected()`: unified connection check (USB: cable+host active; wireless: module reports CONNECTED)
- Replaced `md_getp_state()` hacking for USB mode with proper `charging_state + USB_DRIVER.state` tracking
- Activity tracking watches `wireless_is_connected()` transitions instead of raw module state
- Properly detects USB cable removal, wireless disconnect, and connection establishment
- Separate disconnect timeout (30 s, not reset by keypresses) and idle timeout (30 s, reset on input)
- Board won't sleep while pairing is pending (long-press held), blink indicators are running, or USB host is active
- `wireless_devs_change` skips redundant module command and board callback when nothing changed

### Transport

- `USB_POWER_DOWN_DELAY` increased from 3 s to 10 s
- USB suspend now triggers `sleep_request()` instead of blocking `suspend_power_down()` loop
- `set_transport` adds no-op guard when transport already matches
- Transport switch order reversed: disable old transport first, then enable new
- Removed `KEEP_USB_CONNECTION_IN_WIRELESS_MODE` ifdefs
- Removed `process_action_kb()` USB wakeup function
- Removed `usb_remote_host()` function
- `wls_transport_enable` and `usb_transport_enable` made static

### RGB Indicator System (fader v2, new subsystem)

- Per-LED fader registry: central pool of `fader_t` structs, one per LED, get-or-create via `fader_register(led)`
- 3-priority RGB target stack: STATUS (caps lock, charging), OVERLAY (Fn layer highlights), INDICATOR (blink indicators)
- Deferred change detection: `fader_set()` is side-effect-free; `fader_update()` detects changes and restarts fades
- Board brightness fader: private scalar fader in `board.c`, dims when indicators/overlays are active or board is disconnected
- Blink indicators snap to full color on creation, pulse between full and `{1,1,1}` (prevents priority fall-through to caps white)
- Charger status LED (yellow charging, green full) separated from battery query bar (Fn+Ctrl, 10-segment)
- Low-battery warning blink on charge LED; deep discharge protection (60 s at 0% triggers deep sleep)
- Charge full indicator hidden when in USB-only mode (DIP or connected)
- Fn overlay system: single `overlay` integer from Fn+Ctrl/Alt held state; three overlays (status, help, danger)
- `indicator_frame()` is the single master frame callback; replaced scattered `rgb_matrix_hs_indicator` functions
- LED power management: auto-enable/disable RGB matrix engine based on `indicators_leds_needed()`

### Keymap

- Reduced from 5 layers to 4: single BASE layer with runtime Mac/Win toggle via `SYS_TOG` (Fn+Caps)
- Removed separate Mac base layer; Mac/Win switching uses `user_config` EEPROM persistence
- `MO(_FL)` replaced by custom `FN_LAYER` keycode that dynamically selects MAC_FN or WIN_FN
- Layer names changed: `_BL/_FL/_MBL/_MFL/_FBL` to `BASE/MAC_FN/WIN_FN/XTRA`
- BT/USB/2G4 keys moved from number row to home row (H=USB, J-'=BT1-5, \\=2G4)
- Added BT4 and BT5 keys (vendor supported only 3 BT profiles)
- Added mouse keys on Fn layers: WASD=movement, QER=scroll/btn3, Space=btn1, F=btn2
- Added `MS_RAMP` ramped mouse acceleration: holds ACL1, ramps to ACL2 after 300 ms
- Added `KC_SIRI` (Cmd+Space with 20 ms hold)
- Added `KC_GAME` gaming mode toggle (WASD to arrows, EEPROM persistent)
- Added `NK_TOGG` NKRO toggle on Fn+N
- Added `GU_TOGG` Win key lock (blocked in Mac mode) with visual indicator
- Added Fn overlay system: `FN_STAT` (Fn+RCtrl) shows toggle states, `FN_HELP` (Fn+RAlt) shows shortcuts
- Added XTRA danger layer: Fn+Ctrl+Alt activates layer with QK_BOOT (Esc) and EE_CLR (Del) only
- Added transport lock: `KB_LOCK` (Fn+Esc) with Konami code unlock sequence
- DIP switch handler: middle position sets USB-power-only mode (`dip_usb_only` flag)
- RGB keycodes updated from `RGB_*` to `RM_*` (QMK naming convention)
- Encoder Fn maps changed from transparent to `RM_HUED`/`RM_HUEU`
- Removed entire RGB recording system (`rgbrec_*`, 4 channels of per-key color presets)

### Board Logic (m1_v5_uk.c)

- Removed all `#ifdef WIRELESS_ENABLE` guards (always set for this board)
- `confinfo_t` simplified: removed `flag`, `record_channel`, `record_last_mode`, `dir_flag`, `ctrl_app_flag`; added `rgb_off`
- EEPROM functions changed to `eeconfig_*_kb_datablock` with offset; added validation for stale/erased data
- Wireless init deferred via `defer_exec(1, ...)` to avoid racing with `protocol_post_init()`
- USB cable detection at boot forces USB mode
- `suspend_power_down_kb` made non-blocking: gradual fader-based fade, cuts LED power only at brightness 0
- `suspend_wakeup_init_kb` skips transport reinit when transport-locked
- Charging state GPIO polling runs even when transport-locked (for charge LED)
- `wireless_devs_change_kb` collapsed device indicator to table lookup; skips when transport-locked
- `wireless_post_task` simplified to single `wls_activity_hook()` call
- Added `wls_is_pair_pending()` for sleep guard
- Removed DIP switch pin mode detection (`SYSTEM_WIN_PIN`/`SYSTEM_MAC_PIN`); uses `keyboard.json` DIP support
- Removed all `rgbrec_*` calls, `hs_rgb_*` indicator functions, `query()` battery display, `hs_reset_settings`

### Config and Build System

- MCU linker script overridden to `WB32FQ95xC` (256KB flash, 36KB RAM; vendor used default xB 128KB/28KB)
- Debounce changed from `sym_defer_g` at 5 ms to `sym_eager_pk` at 5 ms
- `INDICATOR_COUNT` set to 16 (vendor had 99); `FADER_POOL_SIZE` set to 64
- All `HS_*` config defines renamed: `HS_BAT_CABLE_PIN`→`BAT_CABLE_PIN`, `HS_LED_BOOSTING_PIN`→`LED_BOOST_PIN`, etc.
- Added `LED_INDEX_BT4` and `LED_INDEX_BT5` (5 BT profiles)
- BT indicator colors changed from blue to cyan
- Added `INDICATOR_FADE_MS` (200 ms), `INDICATOR_BOARD_DIM` (50/255)
- Added connection blink configuration: `USB_BLINK_COUNT`/`INTERVAL`, `WLS_BLINK_COUNT`/`INTERVAL`, `WLS_PAIR_BLINK_COUNT`/`INTERVAL`
- Added mouse keys speed/interval configuration
- Added battery query display color/threshold defines
- EEPROM layout redesigned: removed `RGBREC_*` defines; added `EECONFIG_KB_DATA_SIZE` (36)
- UART defines renamed: `SERIAL_DRIVER`→`UART_DRIVER`, `SD1_TX_PIN`→`UART_TX_PIN`, `SD1_RX_PIN`→`UART_RX_PIN`
- Removed `RGB_MATRIX_CUSTOM_USER` and custom `RGBR_PLAY` animation
- Added `flower_blooming`, `riverflow`, `starlight` RGB animations
- `max_brightness` increased from 104 to 200
- RGB matrix LED coordinate map rewritten (corrected y-offsets)
- Default NKRO enabled via `keyboard.json` host config
- Added `USB_SUSPEND_WAKEUP_DELAY` (200 ms) and `USB_POWER_DOWN_DELAY` (5000 ms)

## Building

```sh
# Using Docker (recommended)
./util/docker_build.sh monsgeek/m1_v5/m1_v5_uk:default

# Or directly (requires qmk-cli)
make monsgeek/m1_v5/m1_v5_uk:default
```

See the [board README](keyboards/monsgeek/m1_v5/m1_v5_uk/README.md) for flashing and bootloader instructions.

---

# Quantum Mechanical Keyboard Firmware

[![Current Version](https://img.shields.io/github/tag/qmk/qmk_firmware.svg)](https://github.com/qmk/qmk_firmware/tags)
[![Discord](https://img.shields.io/discord/440868230475677696.svg)](https://discord.gg/qmk)
[![Docs Status](https://img.shields.io/badge/docs-ready-orange.svg)](https://docs.qmk.fm)
[![GitHub contributors](https://img.shields.io/github/contributors/qmk/qmk_firmware.svg)](https://github.com/qmk/qmk_firmware/pulse/monthly)
[![GitHub forks](https://img.shields.io/github/forks/qmk/qmk_firmware.svg?style=social&label=Fork)](https://github.com/qmk/qmk_firmware/)

This is a keyboard firmware based on the [tmk\_keyboard firmware](https://github.com/tmk/tmk_keyboard) with some useful features for Atmel AVR and ARM controllers, and more specifically, the [OLKB product line](https://olkb.com), the [ErgoDox EZ](https://ergodox-ez.com) keyboard, and the Clueboard product line.

## Documentation

* [See the official documentation on docs.qmk.fm](https://docs.qmk.fm)

The docs are powered by [VitePress](https://vitepress.dev/). They are also viewable offline; see [Previewing the Documentation](https://docs.qmk.fm/#/contributing?id=previewing-the-documentation) for more details.

You can request changes by making a fork and opening a [pull request](https://github.com/qmk/qmk_firmware/pulls).

## Supported Keyboards

* [Planck](/keyboards/planck/)
* [Preonic](/keyboards/preonic/)
* [ErgoDox EZ](/keyboards/ergodox_ez/)
* [Clueboard](/keyboards/clueboard/)
* [Cluepad](/keyboards/clueboard/17/)
* [Atreus](/keyboards/atreus/)

The project also includes community support for [lots of other keyboards](/keyboards/).

## Maintainers

QMK is developed and maintained by Jack Humbert of OLKB with contributions from the community, and of course, [Hasu](https://github.com/tmk). The OLKB product firmwares are maintained by [Jack Humbert](https://github.com/jackhumbert), the Ergodox EZ by [ZSA Technology Labs](https://github.com/zsa), the Clueboard by [Zach White](https://github.com/skullydazed), and the Atreus by [Phil Hagelberg](https://github.com/technomancy).

## Official Website

[qmk.fm](https://qmk.fm) is the official website of QMK, where you can find links to this page, the documentation, and the keyboards supported by QMK.
