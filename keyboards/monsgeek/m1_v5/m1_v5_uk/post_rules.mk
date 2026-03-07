RGB_MATRIX_CUSTOM_KB = yes
include keyboards/monsgeek/m1_v5/m1_v5_uk/rgb_record/rgb_record.mk

ifeq ($(strip $(WIRELESS_ENABLE)), yes)
    include keyboards/monsgeek/m1_v5/m1_v5_uk/wls/wls.mk
    include keyboards/monsgeek/wireless/wireless.mk
endif
