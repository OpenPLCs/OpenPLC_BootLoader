/*
 * safe_outputs.c -- see safe_outputs.h.
 */
#include "safe_outputs.h"
#include "main.h"
#include "knx_tx_level.h"

/* Pin source: $HW/STM32H743IIK6_GPIO_ASSIGNMENT_Schaeffer_Bridge_20260822.xlsx,
 * rows 99-106 (HSFET_1..8, the VNQ5160K-E inputs) and 92-93 (AOUT1/AOUT2,
 * which feed the XTR111 VIN through 10k: 0 V in is 0 mA out). KNX_TX must not
 * float or the STKNX draws from the bus, and is driven to its idle level, which
 * depends on the TX circuit (knx_tx_level.h): $PROD/docs/hardware/HARDWARE-FACTS.md,
 * KNX interface section. */
typedef struct {
	GPIO_TypeDef *port;
	uint8_t pin;
	uint8_t high;   /* the safe level: 0 everywhere but a KNX_TX idling high */
} safe_pin_t;

static const safe_pin_t k_pins[] = {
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
	{ GPIOB, 14U, KNX_TX_IDLE_LEVEL },   /* KNX_TX, at the bus idle level */
};

void safe_outputs_init(void)
{
	RCC->AHB4ENR |= RCC_AHB4ENR_GPIOAEN | RCC_AHB4ENR_GPIOBEN | RCC_AHB4ENR_GPIOEEN
	              | RCC_AHB4ENR_GPIOHEN | RCC_AHB4ENR_GPIOIEN;
	(void)RCC->AHB4ENR;   /* the enable must land before the first GPIO access */

	for (unsigned i = 0U; i < (sizeof(k_pins) / sizeof(k_pins[0])); i++) {
		GPIO_TypeDef *const p = k_pins[i].port;
		const uint32_t pin = k_pins[i].pin;

		/* Output data first, so the pin is at its safe level the moment it
		 * becomes an output. */
		if (k_pins[i].high != 0U) {
			p->ODR |= (1UL << pin);
		} else {
			p->ODR &= ~(1UL << pin);
		}
		p->OTYPER &= ~(1UL << pin);
		p->PUPDR  &= ~(3UL << (pin * 2U));
		p->MODER   = (p->MODER & ~(3UL << (pin * 2U))) | (1UL << (pin * 2U));
	}
}
