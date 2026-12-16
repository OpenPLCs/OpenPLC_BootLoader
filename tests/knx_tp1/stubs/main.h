/* T4-12 host stub: just enough of the STM32H7 HAL for TestCase/KNX/knx_test.c.
 * The registers are plain variables that test_main.c drives one microsecond
 * at a time; both timers are modelled at 1 MHz. KNX_TX (PB14) is modelled as a
 * pin: its mode (GPIO output, timer alternate function, or floating), its
 * output data bit, and TIM12 CH1's enable and polarity; every HAL call that
 * touches it tells test_main.c (sim_pb14_touched), so a switch that is an
 * edge is seen even when no time passes. */
#pragma once
#include <stdint.h>
#include <stdio.h>
typedef struct { volatile uint32_t CNT, CCR1, CCR3, SR, CCMR1, CCER, ARR, EGR; } TIM_TypeDef;
typedef struct { volatile uint32_t IDR, ODR, PUPDR; } GPIO_TypeDef;
typedef struct { volatile uint32_t D2CFGR; } RCC_TypeDef;
extern TIM_TypeDef sim_tim1, sim_tim12; extern GPIO_TypeDef sim_gpio[8]; extern RCC_TypeDef sim_rcc;
#define TIM1 (&sim_tim1)
#define TIM12 (&sim_tim12)
#define GPIOA (&sim_gpio[0])
#define GPIOB (&sim_gpio[1])
#define GPIOD (&sim_gpio[3])
#define GPIOG (&sim_gpio[6])
#define GPIOH (&sim_gpio[7])
#define RCC (&sim_rcc)
#define RCC_D2CFGR_D2PPRE1_Pos 4
#define RCC_D2CFGR_D2PPRE1 (7u<<4)
#define RCC_D2CFGR_D2PPRE2_Pos 8
#define RCC_D2CFGR_D2PPRE2 (7u<<8)
#define TIM_SR_UIF 1u
#define TIM_SR_CC3IF 8u
#define TIM_SR_CC3OF (1u<<11)
#define TIM_CCMR1_OC1PE (1u<<3)
#define TIM_CCER_CC1E (1u<<0)
#define TIM_CCER_CC1P (1u<<1)
#define GPIO_PIN_7 (1u<<7)
#define GPIO_PIN_10 (1u<<10)
#define GPIO_PIN_11 (1u<<11)
#define GPIO_PIN_12 (1u<<12)
#define GPIO_PIN_14 (1u<<14)
typedef enum { GPIO_PIN_RESET=0, GPIO_PIN_SET } GPIO_PinState;
typedef struct { uint32_t Pin, Mode, Pull, Speed, Alternate; } GPIO_InitTypeDef;
enum { GPIO_MODE_INPUT, GPIO_MODE_OUTPUT_PP, GPIO_MODE_AF_PP, GPIO_NOPULL, GPIO_PULLUP, GPIO_SPEED_FREQ_LOW, GPIO_SPEED_FREQ_HIGH, GPIO_AF1_TIM1, GPIO_AF2_TIM12 };
typedef struct { uint32_t Prescaler, CounterMode, Period, ClockDivision, RepetitionCounter, AutoReloadPreload; } TIM_Base_InitTypeDef;
typedef struct { TIM_TypeDef *Instance; TIM_Base_InitTypeDef Init; } TIM_HandleTypeDef;
typedef struct { uint32_t ICPolarity, ICSelection, ICPrescaler, ICFilter; } TIM_IC_InitTypeDef;
typedef struct { uint32_t OCMode, Pulse, OCPolarity, OCFastMode; } TIM_OC_InitTypeDef;
typedef enum { HAL_OK=0, HAL_ERROR } HAL_StatusTypeDef;
enum { TIM_COUNTERMODE_UP, TIM_CLOCKDIVISION_DIV1, TIM_AUTORELOAD_PRELOAD_DISABLE, TIM_AUTORELOAD_PRELOAD_ENABLE, TIM_ICPOLARITY_BOTHEDGE, TIM_ICSELECTION_DIRECTTI, TIM_ICPSC_DIV1, TIM_OCMODE_PWM1, TIM_OCPOLARITY_HIGH, TIM_OCPOLARITY_LOW, TIM_OCFAST_DISABLE, TIM_CHANNEL_1, TIM_CHANNEL_3, TIM_IT_CC3, TIM_IT_UPDATE };
enum { TIM1_CC_IRQn, TIM8_BRK_TIM12_IRQn };
#define __HAL_RCC_GPIOA_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOD_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOG_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOH_CLK_ENABLE() ((void)0)
#define __HAL_RCC_TIM1_CLK_ENABLE() ((void)0)
#define __HAL_RCC_TIM12_CLK_ENABLE() ((void)0)
#define __HAL_TIM_ENABLE_IT(h,i) ((void)0)
/* PB14's mode: SIM_PIN_FLOAT until something drives it (also what
 * HAL_GPIO_DeInit leaves: analog mode). */
enum { SIM_PIN_FLOAT, SIM_PIN_OUTPUT, SIM_PIN_AF };
extern int sim_pb14_mode;
void sim_pb14_touched(void);
static inline int sim_is_pb14(GPIO_TypeDef *g, uint32_t p){return (g==GPIOB)&&((p&GPIO_PIN_14)!=0u);}
static inline void HAL_GPIO_Init(GPIO_TypeDef *g, GPIO_InitTypeDef *i){
	if(sim_is_pb14(g,i->Pin)){sim_pb14_mode=(i->Mode==GPIO_MODE_OUTPUT_PP)?SIM_PIN_OUTPUT:(i->Mode==GPIO_MODE_AF_PP)?SIM_PIN_AF:SIM_PIN_FLOAT;sim_pb14_touched();}}
static inline void HAL_GPIO_DeInit(GPIO_TypeDef *g, uint32_t p){if(sim_is_pb14(g,p)){sim_pb14_mode=SIM_PIN_FLOAT;sim_pb14_touched();}}
static inline void HAL_GPIO_WritePin(GPIO_TypeDef *g, uint32_t p, GPIO_PinState s){
	if(s==GPIO_PIN_SET){g->ODR|=p;}else{g->ODR&=~p;}
	if(sim_is_pb14(g,p)){sim_pb14_touched();}}
static inline void HAL_GPIO_TogglePin(GPIO_TypeDef *g, uint32_t p){(void)g;(void)p;}
extern uint32_t sim_prio[2];   /* NVIC priority per IRQ, as knx_test.c set it */
static inline void HAL_NVIC_SetPriority(int n, uint32_t a, uint32_t b){sim_prio[n]=a;(void)b;}
static inline void HAL_NVIC_EnableIRQ(int n){(void)n;}
static inline uint32_t HAL_RCC_GetPCLK1Freq(void){return 1000000u;}
static inline uint32_t HAL_RCC_GetPCLK2Freq(void){return 1000000u;}
static inline HAL_StatusTypeDef HAL_TIM_IC_Init(TIM_HandleTypeDef *h){(void)h;return HAL_OK;}
static inline HAL_StatusTypeDef HAL_TIM_IC_ConfigChannel(TIM_HandleTypeDef *h, TIM_IC_InitTypeDef *c, uint32_t ch){(void)h;(void)c;(void)ch;return HAL_OK;}
static inline HAL_StatusTypeDef HAL_TIM_IC_Start(TIM_HandleTypeDef *h, uint32_t ch){(void)h;(void)ch;return HAL_OK;}
static inline HAL_StatusTypeDef HAL_TIM_PWM_Init(TIM_HandleTypeDef *h){h->Instance->ARR=h->Init.Period;return HAL_OK;}
/* As the real HAL: the channel's polarity goes to CCER here, its enable in Start. */
static inline HAL_StatusTypeDef HAL_TIM_PWM_ConfigChannel(TIM_HandleTypeDef *h, TIM_OC_InitTypeDef *c, uint32_t ch){(void)ch;h->Instance->CCR1=c->Pulse;h->Instance->CCMR1|=TIM_CCMR1_OC1PE;
	if(c->OCPolarity==TIM_OCPOLARITY_LOW){h->Instance->CCER|=TIM_CCER_CC1P;}else{h->Instance->CCER&=~TIM_CCER_CC1P;}
	if(h->Instance==TIM12){sim_pb14_touched();}return HAL_OK;}
static inline HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *h, uint32_t ch){(void)ch;h->Instance->CCER|=TIM_CCER_CC1E;if(h->Instance==TIM12){sim_pb14_touched();}return HAL_OK;}
uint32_t HAL_GetTick(void);
void HAL_Delay(uint32_t ms);
