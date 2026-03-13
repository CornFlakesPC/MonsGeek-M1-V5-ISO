# M1 V5 VIA

* Keyboard Maintainer: [twelho](https://github.com/twelho)
* Hardware Supported: M1 V5 VIA
* Hardware Availability: M1 V5 VIA

Make example for this keyboard (after setting up your build environment):

    make monsgeek/m1_v5/m1_v5_uk/:default

Flashing example for this keyboard:

    make monsgeek/m1_v5/m1_v5_uk/:default:flash

To reset the board into bootloader mode, do one of the following:

* Bridge the two ground contacts of the Space bar switch on the bottom side of the PCB while connecting the USB cable
* Hold the Escape key while connecting the USB cable (also erases persistent settings)
* Fn + Right Alt + Right Ctrl + Esc will reset the board to bootloader mode if you have flashed the default QMK keymap

See the [build environment setup](https://docs.qmk.fm/#/getting_started_build_tools) and the [make instructions](https://docs.qmk.fm/#/getting_started_make_guide) for more information. Brand new to QMK? Start with our [Complete Newbs Guide](https://docs.qmk.fm/#/newbs).
