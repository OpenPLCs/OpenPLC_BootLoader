/*
 * fault_stop.c
 *
 * Decision 208: stop with every output safe and LED3 telling it is a fault.
 * See fault_stop.h; mirrored byte for byte with
 * OpenPLC_Arduino_PKG/cores/arduino/stm32/fault_stop.c.
 *
 * Registers only -- no HAL, no interrupts, nothing in .bss -- because this
 * runs from fault handlers, possibly before the C runtime is set up.
 */

#include "fault_stop.h"
#include "stm32h7xx.h"

typedef struct {
    GPIO_TypeDef *port;
    uint8_t pin;
    uint8_t high;   /* the safe level: 0 everywhere but KNX_TX */
} fault_pin_t;

/* Driven as push-pull outputs to their safe level. DO and AO pins as in
 * safe_outputs.c ($HW GPIO assignment rows 92-93, 99-106) and the relay coils,
 * which MX_GPIO_Init() drives low at boot, all low; KNX_TX high = bus idle. */
static const fault_pin_t k_off[] = {
    { GPIOB, 13U, 0U },   /* DO1 */
    { GPIOB,  0U, 0U },   /* DO2 */
    { GPIOH, 15U, 0U },   /* DO3 */
    { GPIOE,  4U, 0U },   /* DO4 */
    { GPIOA,  8U, 0U },   /* DO5 */
    { GPIOA,  9U, 0U },   /* DO6 */
    { GPIOI,  7U, 0U },   /* DO7 */
    { GPIOE,  5U, 0U },   /* DO8 */
    { GPIOA,  4U, 0U },   /* AO1 VIN */
    { GPIOA,  5U, 0U },   /* AO2 VIN */
    { GPIOB, 14U, 1U },   /* KNX_TX */
    { GPIOI,  8U, 0U },   /* RY1 */
    { GPIOI, 10U, 0U },   /* RY2 */
    { GPIOI, 11U, 0U },   /* RY3 */
    { GPIOG,  7U, 0U },   /* RY4 */
    { GPIOG,  3U, 0U },   /* RY5 */
    { GPIOD,  3U, 0U },   /* RY6 */
};

#define LED3_PORT      GPIOE   /* PE2, high = on (HARDWARE-FACTS.md, "三个 LED") */
#define LED3_PIN       2U
#define FAULT_ON_MS    200U
#define FAULT_OFF_MS   1800U

static void drive(GPIO_TypeDef *p, uint32_t pin, int high)
{
    p->BSRR    = high ? (1UL << pin) : (1UL << (pin + 16U));
    p->OTYPER &= ~(1UL << pin);
    p->PUPDR  &= ~(3UL << (pin * 2U));
    p->MODER   = (p->MODER & ~(3UL << (pin * 2U))) | (1UL << (pin * 2U));
}

/* SystemCoreClock is only right once the C runtime and the clock setup have
 * run; before that the core is on HSI. */
static uint32_t core_hz(void)
{
    const uint32_t hz = SystemCoreClock;

    return ((hz >= 8000000UL) && (hz <= 480000000UL)) ? hz : 64000000UL;
}

/* SysTick polled, its interrupt off: 1 ms per wrap. */
static void wait_ms(uint32_t ms)
{
    while (ms-- > 0U) {
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0U) {
        }
    }
}

void fault_stop(void)
{
    __disable_irq();

    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOAEN | RCC_AHB4ENR_GPIOBEN | RCC_AHB4ENR_GPIODEN
                  | RCC_AHB4ENR_GPIOEEN | RCC_AHB4ENR_GPIOGEN | RCC_AHB4ENR_GPIOHEN
                  | RCC_AHB4ENR_GPIOIEN;
    (void)RCC->AHB4ENR;

    /* The DAC would keep driving AO1 / AO2 through the analog switch. */
    if ((RCC->APB1LENR & RCC_APB1LENR_DAC12EN) != 0U) {
        DAC1->CR = 0U;
    }
    for (unsigned i = 0U; i < (sizeof(k_off) / sizeof(k_off[0])); i++) {
        drive(k_off[i].port, k_off[i].pin, k_off[i].high);
    }
    drive(LED3_PORT, LED3_PIN, 0);

    SysTick->CTRL = 0U;
    SysTick->LOAD = (core_hz() / 1000U) - 1U;
    SysTick->VAL  = 0U;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;

    for (;;) {
        LED3_PORT->BSRR = 1UL << LED3_PIN;
        wait_ms(FAULT_ON_MS);
        LED3_PORT->BSRR = 1UL << (LED3_PIN + 16U);
        wait_ms(FAULT_OFF_MS);
    }
}
