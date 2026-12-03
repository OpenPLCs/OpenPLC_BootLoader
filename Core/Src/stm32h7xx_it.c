/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file    stm32h7xx_it.c
 * @brief   Interrupt Service Routines.
 ******************************************************************************
 * @attention
 *
 * Copyright (c) 2023 STMicroelectronics.
 * All rights reserved.
 *
 * This software is licensed under terms that can be found in the LICENSE file
 * in the root directory of this software component.
 * If no LICENSE file comes with this software, it is provided AS-IS.
 *
 ******************************************************************************
 */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "stm32h7xx_it.h"
/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

#include "boot_log.h"
#include "boot_fault.h"
#include "fault_stop.h"
#include <stdbool.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN TD */

/* USER CODE END TD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* The fault handlers have to be naked, which cannot be expressed inside the
 * bodies CubeMX generates. Rename the generated ones out of the way; the real
 * ones are defined in USER CODE 1 at the end of this file, so regenerating from
 * the .ioc no longer removes them. */
#define HardFault_Handler   HardFault_Handler_generated_unused
#define MemManage_Handler   MemManage_Handler_generated_unused
#define BusFault_Handler    BusFault_Handler_generated_unused
#define UsageFault_Handler  UsageFault_Handler_generated_unused
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN PFP */
void IT_Fault_Report(uint32_t *frame, uint32_t exc_return, uint32_t which);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/* External variables --------------------------------------------------------*/
extern PCD_HandleTypeDef hpcd_USB_OTG_FS;
extern TIM_HandleTypeDef htim6;

/* USER CODE BEGIN EV */

/* USER CODE END EV */

/******************************************************************************/
/*           Cortex Processor Interruption and Exception Handlers          */
/******************************************************************************/
/**
  * @brief This function handles Non maskable interrupt.
  */
void NMI_Handler(void)
{
  /* USER CODE BEGIN NonMaskableInt_IRQn 0 */

  /* USER CODE END NonMaskableInt_IRQn 0 */
  /* USER CODE BEGIN NonMaskableInt_IRQn 1 */
	while (1) {
	}
  /* USER CODE END NonMaskableInt_IRQn 1 */
}

/**
  * @brief This function handles Hard fault interrupt.
  */
void HardFault_Handler(void)
{
  /* USER CODE BEGIN HardFault_IRQn 0 */

  /* USER CODE END HardFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_HardFault_IRQn 0 */
    /* USER CODE END W1_HardFault_IRQn 0 */
  }
}

/**
  * @brief This function handles Memory management fault.
  */
void MemManage_Handler(void)
{
  /* USER CODE BEGIN MemoryManagement_IRQn 0 */

  /* USER CODE END MemoryManagement_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_MemoryManagement_IRQn 0 */
    /* USER CODE END W1_MemoryManagement_IRQn 0 */
  }
}

/**
  * @brief This function handles Pre-fetch fault, memory access fault.
  */
void BusFault_Handler(void)
{
  /* USER CODE BEGIN BusFault_IRQn 0 */

  /* USER CODE END BusFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_BusFault_IRQn 0 */
    /* USER CODE END W1_BusFault_IRQn 0 */
  }
}

/**
  * @brief This function handles Undefined instruction or illegal state.
  */
void UsageFault_Handler(void)
{
  /* USER CODE BEGIN UsageFault_IRQn 0 */

  /* USER CODE END UsageFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_UsageFault_IRQn 0 */
    /* USER CODE END W1_UsageFault_IRQn 0 */
  }
}

/**
  * @brief This function handles System service call via SWI instruction.
  */
void SVC_Handler(void)
{
  /* USER CODE BEGIN SVCall_IRQn 0 */

  /* USER CODE END SVCall_IRQn 0 */
  /* USER CODE BEGIN SVCall_IRQn 1 */

  /* USER CODE END SVCall_IRQn 1 */
}

/**
  * @brief This function handles Debug monitor.
  */
void DebugMon_Handler(void)
{
  /* USER CODE BEGIN DebugMonitor_IRQn 0 */

  /* USER CODE END DebugMonitor_IRQn 0 */
  /* USER CODE BEGIN DebugMonitor_IRQn 1 */

  /* USER CODE END DebugMonitor_IRQn 1 */
}

/**
  * @brief This function handles Pendable request for system service.
  */
void PendSV_Handler(void)
{
  /* USER CODE BEGIN PendSV_IRQn 0 */

  /* USER CODE END PendSV_IRQn 0 */
  /* USER CODE BEGIN PendSV_IRQn 1 */

  /* USER CODE END PendSV_IRQn 1 */
}

/**
  * @brief This function handles System tick timer.
  */
void SysTick_Handler(void)
{
  /* USER CODE BEGIN SysTick_IRQn 0 */

  /* USER CODE END SysTick_IRQn 0 */

  /* USER CODE BEGIN SysTick_IRQn 1 */

  /* USER CODE END SysTick_IRQn 1 */
}

/******************************************************************************/
/* STM32H7xx Peripheral Interrupt Handlers                                    */
/* Add here the Interrupt Handlers for the used peripherals.                  */
/* For the available peripheral interrupt handler names,                      */
/* please refer to the startup file (startup_stm32h7xx.s).                    */
/******************************************************************************/

/**
  * @brief This function handles TIM6 global interrupt, DAC1_CH1 and DAC1_CH2 underrun error interrupts.
  */
void TIM6_DAC_IRQHandler(void)
{
  /* USER CODE BEGIN TIM6_DAC_IRQn 0 */

  /* USER CODE END TIM6_DAC_IRQn 0 */
  HAL_TIM_IRQHandler(&htim6);
  /* USER CODE BEGIN TIM6_DAC_IRQn 1 */

  /* USER CODE END TIM6_DAC_IRQn 1 */
}

/**
  * @brief This function handles USB On The Go FS global interrupt.
  */
void OTG_FS_IRQHandler(void)
{
  /* USER CODE BEGIN OTG_FS_IRQn 0 */

  /* USER CODE END OTG_FS_IRQn 0 */
  HAL_PCD_IRQHandler(&hpcd_USB_OTG_FS);
  /* USER CODE BEGIN OTG_FS_IRQn 1 */

  /* USER CODE END OTG_FS_IRQn 1 */
}

/* USER CODE BEGIN 1 */
#undef HardFault_Handler
#undef MemManage_Handler
#undef BusFault_Handler
#undef UsageFault_Handler

/*
 * The real fault handlers. Naked so that no compiler prologue runs before the
 * stack pointer is read: the exception frame sits where SP was on exception
 * entry. EXC_RETURN bit 2 says which stack the core used, and is passed on so
 * the report can name it.
 */
__attribute__((naked)) void HardFault_Handler(void)
{
  __asm volatile (
    "tst   lr, #4        \n"
    "ite   eq            \n"
    "mrseq r0, msp       \n"
    "mrsne r0, psp       \n"
    "mov   r1, lr        \n"
    "movs  r2, #1        \n"
    "b     IT_Fault_Report\n"
  );
}

__attribute__((naked)) void MemManage_Handler(void)
{
  __asm volatile (
    "tst   lr, #4        \n"
    "ite   eq            \n"
    "mrseq r0, msp       \n"
    "mrsne r0, psp       \n"
    "mov   r1, lr        \n"
    "movs  r2, #2        \n"
    "b     IT_Fault_Report\n"
  );
}

__attribute__((naked)) void BusFault_Handler(void)
{
  __asm volatile (
    "tst   lr, #4        \n"
    "ite   eq            \n"
    "mrseq r0, msp       \n"
    "mrsne r0, psp       \n"
    "mov   r1, lr        \n"
    "movs  r2, #3        \n"
    "b     IT_Fault_Report\n"
  );
}

__attribute__((naked)) void UsageFault_Handler(void)
{
  __asm volatile (
    "tst   lr, #4        \n"
    "ite   eq            \n"
    "mrseq r0, msp       \n"
    "mrsne r0, psp       \n"
    "mov   r1, lr        \n"
    "movs  r2, #4        \n"
    "b     IT_Fault_Report\n"
  );
}

/* Appends " <key>0x<8 hex digits>" at p; returns the new end. */
static char *fault_put_hex(char *p, const char *key, uint32_t v)
{
    static const char hex[] = "0123456789abcdef";

    *p++ = ' ';
    while (*key != '\0') {
        *p++ = *key++;
    }
    *p++ = '0';
    *p++ = 'x';
    for (int shift = 28; shift >= 0; shift -= 4) {
        *p++ = hex[(v >> shift) & 0xFU];
    }
    return p;
}

/* One "[sys][FAULT] <name> pc=... lr=... cfsr=... hfsr=... bfar=..." record in
 * the boot log, built by hand so a broken heap or stdio cannot stop it.
 * Format: $PROD/docs/modules/M1/BOOT-LOG.md */
static void fault_log_record(const char *name, const uint32_t *frame,
                             uint32_t cfsr, uint32_t hfsr)
{
    char line[BOOT_LOG_LINE_MAX];
    char *p = line;
    const char *s;

    for (s = BOOT_LOG_TAG_FAULT; *s != '\0'; s++) {
        *p++ = *s;
    }
    for (s = name; *s != '\0'; s++) {
        *p++ = *s;
    }
    p = fault_put_hex(p, "pc=", frame[6]);
    p = fault_put_hex(p, "lr=", frame[5]);
    p = fault_put_hex(p, "cfsr=", cfsr);
    p = fault_put_hex(p, "hfsr=", hfsr);
    p = fault_put_hex(p, "bfar=", SCB->BFAR);
    (void) boot_log_write(line, (size_t) (p - line));
}

/*
 * Called from the naked handlers above with the exception frame still intact.
 *
 * Decision 208 ($PROD/docs/tables/DECISIONS.md): a fault stops the board the
 * way a PLC does -- one [FAULT] line in the boot log, the fault noted in SRAM4
 * (boot_fault.h), every output safe and LED3 blinking (fault_stop.h) -- and
 * waits for RESET or a power cut. Never resets by itself. No printf: a fault
 * can come before the C runtime is set up (even before main()), and printf
 * then faults itself, which is what locked board ...3938 on 2026-12-03.
 *
 * Nothing here may rely on .data or .bss. RCC->RSR still holding the power-on
 * flag means main() has not latched it yet, so SRAM4 may be unwritten since
 * power-on and must not be read (ECC): the boot log is skipped and
 * boot_fault_note() starts the area afresh.
 */
void IT_Fault_Report(uint32_t *frame, uint32_t exc_return, uint32_t which)
{
    static const char * const names[] = {
        "Unknown", "HardFault", "MemManage", "BusFault", "UsageFault"
    };
    const uint32_t kind = (which < 5U) ? which : 0U;
    const bool written = ((RCC->RSR & RCC_RSR_PORRSTF) == 0U);

    (void) exc_return;
    if (written) {
        fault_log_record(names[kind], frame, SCB->CFSR, SCB->HFSR);
    }
    boot_fault_note((uint8_t) kind, frame[6], written);
    fault_stop();
}
/* USER CODE END 1 */
