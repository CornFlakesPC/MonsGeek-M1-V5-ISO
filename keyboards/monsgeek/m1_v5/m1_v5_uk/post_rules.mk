ifeq ($(strip $(WIRELESS_ENABLE)), yes)
    RGB_MATRIX_CUSTOM_USER = yes
    include keyboards/monsgeek/m1_v5/m1_v5_uk/rgb_record/rgb_record.mk
    include keyboards/monsgeek/m1_v5/m1_v5_uk/wls/wls.mk
    include keyboards/monsgeek/wireless/wireless.mk
endif
