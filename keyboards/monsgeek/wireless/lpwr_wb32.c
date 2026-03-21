// Copyright 2024 Su (@isuua)
// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

/* WB32FQ95 hardware: MCU stop mode entry, EXTI wake source setup,
 * and clock restoration after wake.  Board-agnostic — board-specific
 * GPIO setup goes in sleep_board_exti_setup(). */

#include "quantum.h"
#include "wireless.h"
#include "util.h"

#ifndef LPWR_UART_WAKEUP_DISABLE
#    include "uart.h"
/* UART_RX_PAL_MODE is defined locally in platforms/chibios/drivers/uart_serial.c.
 * Duplicate the fallback here for lpwr_clock_enable(). */
#    ifndef UART_RX_PAL_MODE
#        ifdef USE_GPIOV1
#            define UART_RX_PAL_MODE PAL_MODE_INPUT
#        else
#            define UART_RX_PAL_MODE 7
#        endif
#    endif
#endif

static ioline_t row_pins[MATRIX_ROWS] = MATRIX_ROW_PINS;
static ioline_t col_pins[MATRIX_COLS] = MATRIX_COL_PINS;

#if PAL_USE_CALLBACKS != TRUE
#    error PAL_USE_CALLBACKS must be set to TRUE!
#endif

#if !((DIODE_DIRECTION == ROW2COL) || (DIODE_DIRECTION == COL2ROW))
#    error DIODE_DIRECTION must be one of COL2ROW or ROW2COL!
#endif

// clang-format off
static const uint32_t pre_lp_code[] = {553863175u, 554459777u, 1208378049u, 4026624001u, 688390415u, 554227969u, 3204472833u, 1198571264u, 1073807360u, 1073808388u};
#define PRE_LP() ((void (*)(void))((unsigned int)(pre_lp_code) | 0x01))()

static const uint32_t post_lp_code[] = {553863177u, 554459777u, 1208509121u, 51443856u, 4026550535u, 1745485839u, 3489677954u, 536895496u, 673389632u, 1198578684u, 1073807360u, 536866816u, 1073808388u};
#define POST_LP() ((void (*)(void))((unsigned int)(post_lp_code) | 0x01))()
// clang-format on

extern void __early_init(void);
extern void matrix_init_pins(void);

/* ------------------------------------------------------------------ */
/* EXTI callback — sets wake source from interrupt context               */
/* ------------------------------------------------------------------ */

void palcallback_cb(uint8_t line) __attribute__((weak));
void palcallback_cb(uint8_t line) {}

static void palcallback(void *arg) {
    uint8_t line = (uint32_t)arg & 0xFF;

    switch (line) {
#ifndef LPWR_UART_WAKEUP_DISABLE
        case PAL_PAD(UART_RX_PIN):
            sleep_set_wake_source(WAKE_UART);
            break;
#endif
        case 18:
            sleep_set_wake_source(WAKE_USB);
            break;
        default:
            sleep_set_wake_source(WAKE_MATRIX);
            break;
    }

    palcallback_cb(line);

    irqDeinit();
    EXTI->PR = 0xFFFFFFFF;
}

static void pal_events_init(void) {
    for (uint8_t i = 0; i < 16; i++) {
        _pal_events[i].cb  = palcallback;
        _pal_events[i].arg = (void *)(uint32_t)i;
    }
}

/* ------------------------------------------------------------------ */
/* EXTI init — configure matrix + UART + USB as wake sources            */
/* ------------------------------------------------------------------ */

void lpwr_exti_init(void) {
    pal_events_init();

#if DIODE_DIRECTION == ROW2COL
    for (uint8_t i = 0; i < ARRAY_SIZE(col_pins); i++) {
        if (col_pins[i] != NO_PIN) {
            setPinOutputOpenDrain(col_pins[i]);
            writePinLow(col_pins[i]);
        }
    }
    for (uint8_t i = 0; i < ARRAY_SIZE(row_pins); i++) {
        if (row_pins[i] != NO_PIN) {
            setPinInputHigh(row_pins[i]);
            waitInputPinDelay();
            palEnableLineEvent(row_pins[i], PAL_EVENT_MODE_FALLING_EDGE);
        }
    }
#elif DIODE_DIRECTION == COL2ROW
    for (uint8_t i = 0; i < ARRAY_SIZE(row_pins); i++) {
        if (row_pins[i] != NO_PIN) {
            setPinOutputOpenDrain(row_pins[i]);
            writePinLow(row_pins[i]);
        }
    }
    for (uint8_t i = 0; i < ARRAY_SIZE(col_pins); i++) {
        if (col_pins[i] != NO_PIN) {
            setPinInputHigh(col_pins[i]);
            waitInputPinDelay();
            palEnableLineEvent(col_pins[i], PAL_EVENT_MODE_FALLING_EDGE);
        }
    }
#endif

#ifndef LPWR_UART_WAKEUP_DISABLE
    /* In deep sleep, don't listen for UART (module is shut down).
     * Only matrix and cable/USB can wake. */
    if (!sleep_is_deep()) {
        setPinInput(UART_RX_PIN);
        waitInputPinDelay();
        palEnableLineEvent(UART_RX_PIN, PAL_EVENT_MODE_BOTH_EDGES);
    }
#endif

    palEnableLineEvent(A12, PAL_EVENT_MODE_RISING_EDGE);
    nvicEnableVector(USBP_WKUP_IRQn, 6);

    /* Board-specific EXTI setup (cable detect pin, etc.). */
    sleep_board_exti_setup();

    irqInit();
}

/* ------------------------------------------------------------------ */
/* Clock restore after stop mode                                        */
/* ------------------------------------------------------------------ */

void lpwr_clock_enable_user(void) __attribute__((weak));
void lpwr_clock_enable_user(void) {}

void lpwr_clock_enable(void) {
    __early_init();

    PWR->ANAKEY1 = 0x03;
    PWR->ANAKEY2 = 0x0C;
    ANCTL->USBPCR &= ~(ANCTL_USBPCR_DMSTEN | ANCTL_USBPCR_DPSTEN);
    PWR->ANAKEY1 = 0x00;
    PWR->ANAKEY2 = 0x00;

    RCC->AHBENR1 |= RCC_AHBENR1_CRCSFMEN;
    RCC->AHBENR1 |= RCC_AHBENR1_USBEN;
    RCC->USBFIFOCLKSRC = RCC_USBFIFOCLKSRC_USBCLK;
    RCC->USBFIFOCLKENR = RCC_USBFIFOCLKENR_CLKEN;

#if (WB32_USBPRE == WB32_USBPRE_DIV1P5)
    RCC->USBCLKENR = RCC_USBCLKENR_CLKEN;
    RCC->USBPRE    = RCC_USBPRE_SRCEN;
    RCC->USBPRE   |= RCC_USBPRE_RATIO_1_5;
    RCC->USBPRE   |= RCC_USBPRE_DIVEN;
#elif (WB32_USBPRE == WB32_USBPRE_DIV1)
    RCC->USBCLKENR = RCC_USBCLKENR_CLKEN;
    RCC->USBPRE    = RCC_USBPRE_SRCEN;
    RCC->USBPRE   |= 0x00;
#elif (WB32_USBPRE == WB32_USBPRE_DIV2)
    RCC->USBCLKENR = RCC_USBCLKENR_CLKEN;
    RCC->USBPRE    = RCC_USBPRE_SRCEN;
    RCC->USBPRE   |= RCC_USBPRE_RATIO_2;
    RCC->USBPRE   |= RCC_USBPRE_DIVEN;
#elif (WB32_USBPRE == WB32_USBPRE_DIV3)
    RCC->USBCLKENR = RCC_USBCLKENR_CLKEN;
    RCC->USBPRE    = RCC_USBPRE_SRCEN;
    RCC->USBPRE   |= RCC_USBPRE_RATIO_3;
    RCC->USBPRE   |= RCC_USBPRE_DIVEN;
#endif

    rccEnableEXTI();

#if WB32_SERIAL_USE_UART1
    rccEnableUART1();
#endif
#if WB32_SERIAL_USE_UART2
    rccEnableUART2();
#endif
#if WB32_SERIAL_USE_UART3
    rccEnableUART3();
#endif
#if WB32_SPI_USE_QSPI
    rccEnableQSPI();
#endif
#if WB32_SPI_USE_SPIM2
    rccEnableSPIM2();
#endif
#if WB32_I2C_USE_I2C1
    rccEnableI2C1();
#endif
#if WB32_I2C_USE_I2C2
    rccEnableI2C2();
#endif

#if WB32_GPT_USE_TIM1 || WB32_ICU_USE_TIM1 || WB32_PWM_USE_TIM1
    rccEnableTIM1();
#endif
#if WB32_ST_USE_TIM2 || WB32_GPT_USE_TIM2 || WB32_ICU_USE_TIM2 || WB32_PWM_USE_TIM2
    rccEnableTIM2();
#endif
#if WB32_ST_USE_TIM3 || WB32_GPT_USE_TIM3 || WB32_ICU_USE_TIM3 || WB32_PWM_USE_TIM3
    rccEnableTIM3();
#endif
#if WB32_ST_USE_TIM4 || WB32_GPT_USE_TIM4 || WB32_ICU_USE_TIM4 || WB32_PWM_USE_TIM4
    rccEnableTIM4();
#endif

#ifndef LPWR_UART_WAKEUP_DISABLE
    palSetLineMode(UART_RX_PIN, PAL_MODE_ALTERNATE(UART_RX_PAL_MODE) | PAL_OUTPUT_TYPE_PUSHPULL | PAL_OUTPUT_SPEED_HIGHEST);
#endif

    lpwr_clock_enable_user();
}

/* ------------------------------------------------------------------ */
/* MCU stop mode entry                                                  */
/* ------------------------------------------------------------------ */

static void wb32_stop_mode(void) {
    SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk;

    /* Clear pending interrupts that could prevent entering stop mode. */
    EXTI->PR = 0x7FFFF;
    for (uint8_t i = 0; i < 8; i++) {
        for (uint8_t j = 0; j < 32; j++) {
            if (NVIC->ISPR[i] & (0x01UL << j))
                NVIC->ICPR[i] = (0x01UL << j);
        }
    }
    SCB->ICSR |= SCB_ICSR_PENDSTCLR_Msk;

    /* Configure stop mode: LP4, S32KON */
    PWR->CR0 &= 0x09U;
    PWR->CR0 |= 0x3B004U;
    PWR->CFGR = 0x3B3;

    PRE_LP();

    SCB->SCR |= SCB_SCR_SLEEPDEEP_Msk;
    __WFI();
    POST_LP();
    SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;

    SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk;
}

void mcu_stop_mode(void) {
    wb32_stop_mode();
}
