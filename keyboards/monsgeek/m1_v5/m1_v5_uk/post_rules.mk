ifeq ($(strip $(WIRELESS_ENABLE)), yes)
    include keyboards/monsgeek/m1_v5/m1_v5_uk/wls/wls.mk
    include keyboards/monsgeek/wireless/wireless.mk
endif
