# The actual MCU on this board is WB32FQ95RCT6 (xC variant: 256 KB flash, 36 KB RAM).
# QMK defaults to WB32FQ95xB (128 KB flash, 28 KB RAM) — override both the linker
# script and the ChibiOS board variant so the full memory is available.
MCU_LDSCRIPT = WB32FQ95xC
OPT_DEFS += -DWB32FQ95xC

DEBOUNCE_TYPE = asym_eager_defer_pk

SRC += indicators/fader.c \
       indicators/board.c \
       indicators/indicators.c \
       indicators/charge.c \
       indicators/battery.c \
       indicators/wls_indicator.c
