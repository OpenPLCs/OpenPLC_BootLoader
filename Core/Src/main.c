/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : Main program body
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
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>

/* Phase 2 peripherals: CubeMX no longer emits their init calls. */
#include "rng.h"
#include "rtc.h"
#include "crc.h"
#include "fmc.h"
#include "usb_device.h"
#include "lwip.h"

#include "IAP_server.h"
#include "IAP_boot_handoff.h"
#include "safe_outputs.h"
#include "bor_check.h"
#include "iap_auth.h"
#include "net_rand.h"
#include "owner_slot.h"
#include "bootloader_state.h"
#include "boot_log.h"
#include "boot_fault.h"

/* Port test tool: the PC-driven instrument panel for the terminals. Turn it
 * on by defining the symbol in the project's preprocessor settings. */
#ifndef PORTTOOL_ENABLE
#define PORTTOOL_ENABLE 0
#endif
#if PORTTOOL_ENABLE
#include "porttool/porttool.h"
#include "porttool/porttool_age.h"
/* The symbol is set by hand rather than by a build configuration, so the one
 * failure mode is shipping an image with it left on: that board never reaches
 * the IAP server and cannot be updated over USB or Ethernet. Say so in the
 * build log, where it is impossible to miss. */
#warning "PORTTOOL_ENABLE=1: this image is the hardware test tool, NOT a bootloader. It never starts the IAP server."
#endif

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
#ifdef __GNUC__
#define PUTCHAR_PROTOTYPE int __io_putchar(int ch)
#else
#define PUTCHAR_PROTOTYPE int fputc(int ch, FILE *f)
#endif /* __GNUC__ */
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MPU_Config(void);
/* USER CODE BEGIN PFP */

/* Bounded stand-in for ITM_SendChar(): never spin forever on the trace FIFO. */
static void itm_putchar_bounded(uint8_t ch)
{
	if (((ITM->TCR & ITM_TCR_ITMENA_Msk) == 0UL) || ((ITM->TER & 1UL) == 0UL)) {
		return;
	}
	for (uint32_t spins = 0U; spins < 1000U; spins++) {
		if (ITM->PORT[0U].u32 != 0UL) {
			ITM->PORT[0U].u8 = ch;
			return;
		}
	}
}

/* stdout line being collected for the SRAM4 boot log; each line goes in as one
 * record, BOOT_LOG_TAG_BL included. */
static char s_log_line[BOOT_LOG_LINE_MAX];
static size_t s_log_len;

/* A tag with no text after it is a blank line: not worth a record. */
static void boot_log_flush_stdout_line(void)
{
	if (s_log_len > (sizeof(BOOT_LOG_TAG_BL) - 1U)) {
		(void) boot_log_write(s_log_line, s_log_len);
	}
	s_log_len = 0U;
}

void boot_log_flush_stdout(void)
{
	(void) fflush(stdout);
	boot_log_flush_stdout_line();
}

static void boot_log_putc(char ch)
{
	if (ch == '\n') {
		boot_log_flush_stdout_line();
		return;
	}
	if (ch == '\r') {
		return;
	}
	if (s_log_len == 0U) {
		memcpy(s_log_line, BOOT_LOG_TAG_BL, sizeof(BOOT_LOG_TAG_BL) - 1U);
		s_log_len = sizeof(BOOT_LOG_TAG_BL) - 1U;
	}
	s_log_line[s_log_len++] = ch;
	if (s_log_len == sizeof(s_log_line)) {
		boot_log_flush_stdout_line();
	}
}

/* stdout goes to SWO/ITM and the boot log, never to the RS232 terminals
 * (R1-43). Both are bounded: a bootloader must never hang on a log line.
 * The port test tool alone also uses UART4, its command and log channel. */
PUTCHAR_PROTOTYPE {
	itm_putchar_bounded((uint8_t) ch);
	boot_log_putc((char) ch);
#if PORTTOOL_ENABLE
	(void) HAL_UART_Transmit(&huart4, (uint8_t*) &ch, 1, 10);
#endif
	return ch;
}
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* What server_decide() settled on. Phase 2 and the superloop key off it. */
static IAP_Method s_boot_mode = IAP_NONE;

/* Startup window: the system LED blinking is the operator's cue to press BOOT0.
 * It blinks for 2 s, then BOOT0 is read once.
 *
 * No relay, DO or AO moves during boot: a load wired to one would be switched
 * at every power-up (DECISIONS.md #71, IEC 61131-2:2003 6.3.1.4).
 *
 * ⚠️ The judgement is "was the button down at the 2 s mark", NOT "was it held
 * for 2 s". BOOT0 is not looked at while the LED blinks. Holding the button
 * throughout is just the practical way to be sure of covering that one
 * instant, which is what the banner is really telling the operator to do. */
#define BOOT0_WINDOW_MS_TOTAL  2000U
#define BOOT0_WINDOW_BLINK_MS  100U

/* Keep holding past the decision point and it becomes a second gesture:
 * factory reset (requirement R2-02). Ten seconds is far enough from
 * the 2 s mark that nobody reaches it by holding "a bit longer to be sure". */
#define BOOT0_FACTORY_HOLD_MS  10000U

/* A button that never reads as released is a stuck button or a shorted net.
 * Waiting for it forever would leave the board sitting in this loop with no
 * output and no way on, which looks exactly like a dead bootloader. */
#define BOOT0_HOLD_LIMIT_MS    30000U

#define BOOT0_POLL_MS          10U

/* System LED, high = on. Pin: $PROD/docs/hardware/HARDWARE-FACTS.md, "PE2".
 * Not in the .ioc, so configured here; HAL_DeInit() at the jump to the app
 * resets GPIOE, so the app still gets a cold pin (R3-02). */
#define STATUS_LED_PORT        GPIOE
#define STATUS_LED_PIN         GPIO_PIN_2

typedef enum {
	BOOT0_GESTURE_NONE = 0,       /* not down at the decision point            */
	BOOT0_GESTURE_UPLOAD,         /* down at 2 s, released before 10 s         */
	BOOT0_GESTURE_FACTORY_RESET   /* held past 10 s, then released             */
} boot0_gesture_t;

static void status_led_init(void)
{
	GPIO_InitTypeDef init = {0};

	__HAL_RCC_GPIOE_CLK_ENABLE();
	HAL_GPIO_WritePin(STATUS_LED_PORT, STATUS_LED_PIN, GPIO_PIN_RESET);
	init.Pin = STATUS_LED_PIN;
	init.Mode = GPIO_MODE_OUTPUT_PP;
	init.Pull = GPIO_NOPULL;
	init.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(STATUS_LED_PORT, &init);
}

static void status_led_set(bool on)
{
	HAL_GPIO_WritePin(STATUS_LED_PORT, STATUS_LED_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/* Identify blink (R1-44, decision 161): fast blink for 2 s when the PC opens
 * the USB port or sends a unicast UDP request; a new request restarts it.
 * Phase 2 only, so it never overlaps the startup window, and phase 2 leaves
 * only through a reset, so PE2 needs no restore. Same timing as the app
 * (board package cores/arduino/openplc_syslog.cpp). */
#define IDENTIFY_BLINK_MS       2000U
#define IDENTIFY_BLINK_HALF_MS  50U

static volatile bool s_identify_request;

void identify_blink_request(void)
{
	s_identify_request = true;
}

/* Polled from the superloop; never blocks. */
static void identify_blink_poll(void)
{
	static bool s_blinking;
	static bool s_on;
	static uint32_t s_start;
	static uint32_t s_toggled;
	uint32_t now = HAL_GetTick();

	if (s_identify_request) {
		s_identify_request = false;
		s_blinking = true;
		s_start = now;
		s_toggled = now;
		s_on = true;
		status_led_set(true);
	}
	if (!s_blinking) {
		return;
	}
	if ((now - s_start) >= IDENTIFY_BLINK_MS) {
		s_blinking = false;
		status_led_set(false);
	} else if ((now - s_toggled) >= IDENTIFY_BLINK_HALF_MS) {
		s_toggled = now;
		s_on = !s_on;
		status_led_set(s_on);
	}
}

static boot0_gesture_t boot_window(void)
{
	uint32_t held_ms;
	bool armed = false;

	status_led_init();

	/* Printed BEFORE the window, not after: if the board resets partway
	 * through it, the line for the interrupted attempt still reaches the log
	 * and the restart shows up as a second one. */
	printf("Startup window: LED3 blinking fast for %u s\r\n",
			(unsigned)(BOOT0_WINDOW_MS_TOTAL / 1000U));

	for (uint32_t t = 0U; t < BOOT0_WINDOW_MS_TOTAL; t += 2U * BOOT0_WINDOW_BLINK_MS) {
		status_led_set(true);
		HAL_Delay(BOOT0_WINDOW_BLINK_MS);
		status_led_set(false);
		HAL_Delay(BOOT0_WINDOW_BLINK_MS);
	}

	if (boot0_is_pressed() == 0U) {
		return BOOT0_GESTURE_NONE;
	}

	/* Down at the decision point, so the board stays in the bootloader whatever
	 * happens next. Keep watching only to tell the two gestures apart. Nothing
	 * below can change that decision -- it can only add the factory reset. */
	printf("** BOOT0 held - keep holding until LED3 stays lit (%u s after the reset) to "
			"arm a factory reset, or let go now for upload mode **\r\n",
			(unsigned)(BOOT0_FACTORY_HOLD_MS / 1000U));

	held_ms = BOOT0_WINDOW_MS_TOTAL;
	while (boot0_is_pressed() != 0U) {
		if (!armed && (held_ms >= BOOT0_FACTORY_HOLD_MS)) {
			armed = true;
			/* Steady light: "the factory-reset gesture is armed, let go now". */
			status_led_set(true);
			printf("** Factory reset ARMED - release BOOT0 to run it, "
					"or reset the board to cancel **\r\n");
			continue;
		}
		if (held_ms >= BOOT0_HOLD_LIMIT_MS) {
			printf("** BOOT0 still down after %u s - treating it as stuck, "
					"continuing in upload mode **\r\n",
					(unsigned)(BOOT0_HOLD_LIMIT_MS / 1000U));
			status_led_set(false);
			return BOOT0_GESTURE_UPLOAD;
		}
		HAL_Delay(BOOT0_POLL_MS);
		held_ms += BOOT0_POLL_MS;
	}

	status_led_set(false);
	return armed ? BOOT0_GESTURE_FACTORY_RESET : BOOT0_GESTURE_UPLOAD;
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* Latch the reset cause before anything can clear RCC->RSR. The cold-boot
   * test that keeps us from reading never-written ECC SRAM depends on it. */
  boot_handoff_latch_reset_cause();

  /* Every DO off and both AO at 0 mA before anything else runs: MPU, caches,
   * HAL_Init() and the PLL lock below all take time with the pins floating.
   * Decision 81; $PROD/docs/modules/M1/BOOT-SEQUENCE.md. */
  safe_outputs_init();

  /* Enable the three configurable fault exceptions. Left at their reset default
   * they stay disabled and every MemManage / BusFault / UsageFault escalates to
   * HardFault, so IT_Fault_Report() can only ever report "HardFault" and the
   * stacked PC is the escalation point rather than the faulting instruction.
   * Enabled, each fault takes its own vector and the report names it directly.
   *
   * First statement in main(): SCB needs no clock and no init, so this covers
   * the whole boot. A fault before boot_log_init() still reports over SWO/ITM. */
  SCB->SHCSR |= SCB_SHCSR_MEMFAULTENA_Msk | SCB_SHCSR_BUSFAULTENA_Msk
              | SCB_SHCSR_USGFAULTENA_Msk;

  /* Initialise the D-cache RAMs even though the D-cache stays off. They come up
   * random at power-on, tag and ECC bits included, and any invalidate-by-address
   * has to look a tag up before it can act -- landing on a random entry whose
   * ECC does not check out raises an imprecise BusFault. This pass walks the
   * cache by set and way, which writes the tags instead of looking them up, so
   * it is safe on an uninitialised cache; SCB_EnableDCache() opens with the same
   * step for the same reason. Costs tens of microseconds, once. */
  SCB_InvalidateDCache();

  /* After the cache pass (it cleans by address) and before the first printf.
   * A power-on reset leaves SRAM4 unwritten, so the buffer is only read on a
   * warm boot. $PROD/docs/modules/M1/BOOT-LOG.md */
  boot_log_init((boot_handoff_reset_rsr() & RCC_RSR_PORRSTF) != 0U);

  /* USER CODE END 1 */

  /* MPU Configuration--------------------------------------------------------*/
  MPU_Config();

  /* Enable the CPU Cache */

  /* Enable I-Cache---------------------------------------------------------*/
  SCB_EnableICache();

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN SysInit */

  SystemClock_Config();

  /* Phase 1: decide. Only what the decision itself needs is brought up here, so
   * the application inherits none of our peripheral state on the jump path. */
  /* RS232_Enable is left low: the bootloader never powers the transceiver or
   * touches UART4, the RS232 terminals belong to the sketch (R1-43). */
  MX_GPIO_Init();      /* BOOT0 net, relay outputs, RS232_Enable */
#if PORTTOOL_ENABLE
  /* The port test tool alone uses UART4: its command channel and its log. */
  Enable_RX_RS232();   /* the MAX3221 stays in shutdown until this pin is high */
  MX_UART4_Init();
#endif
  bor_level_report();   /* first thing the log can show: IEC-06 */

#if PORTTOOL_ENABLE
  /* Takes the board for the whole session and never returns, so the BOOT0
   * gesture, the start decision, the jump to app and the IAP server below are
   * all unreachable in this image. */
  PortTool_Run();
#endif

  printf("** Checking Starting Mod ...\r\n"
		  "** (to stay in upload mode, press BOOT0 while LED3 blinks fast and release it when the blinking stops)\r\n");

  printf("** Reset cause: %s\r\n", boot_handoff_reset_cause_str());

  {
    boot0_gesture_t gesture = boot_window();

    /* Before anything reads the root area: finishes a sector-15 reclaim a
     * power cut interrupted. */
    bootloader_state_init();

    if (gesture == BOOT0_GESTURE_FACTORY_RESET) {
      /* ⚠️ BEFORE server_decide(), because that is where the owner slot is
       * scanned and reported. Clearing afterwards would make this boot's log
       * describe ownership that had just been thrown away -- the log would
       * contradict the board on the one boot where somebody is certainly
       * reading it.
       *
       * The gesture is the physical gate: ten seconds on a button nobody
       * reaches by accident, on a board somebody is standing at. */
      (void)owner_slot_factory_reset(true);
    }

    /* server_decide() only needs to know whether to stay in the bootloader.
     * Both gestures mean yes; they differ only in what happened above. */
    s_boot_mode = server_decide((gesture == BOOT0_GESTURE_NONE) ? 0U : 1U);
  }

  /* Decision 208: a watchdog reset does not start the application again by
   * itself. It is noted as the last fault stop, and the board stays here with
   * every channel open, so a fixed program can go straight up; RESET runs the
   * application as usual. */
  if ((boot_handoff_reset_rsr() & (RCC_RSR_IWDG1RSTF | RCC_RSR_WWDG1RSTF)) != 0U) {
    boot_fault_note(BOOT_FAULT_WATCHDOG, 0U, true);
    printf("** Watchdog reset: the application is not restarted (decision 208); press RESET to run it\r\n");
    if (s_boot_mode == IAP_NONE) {
      s_boot_mode = IAP_ALL;
    }
  }

  if (s_boot_mode == IAP_NONE) {
    server_jump_to_app();   /* hands the hardware back; never returns */
  }
  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  /* USER CODE BEGIN 2 */

  /* Phase 2: staying in the bootloader. */

  MX_RNG_Init();   /* iap_auth draws the challenge nonce from it */
  net_rand_seed(); /* before MX_LWIP_Init(): lwIP's LWIP_RAND() is rand() */
  MX_RTC_Init();   /* backup-domain witness */
  iap_auth_report_backup_domain();
  MX_CRC_Init();   /* upload checksum */
  MX_FMC_Init();   /* external SDRAM: staging area for the incoming image */

  /* IAP_ALL means the channel is unknown, so open both rather than guess. */
  if ((s_boot_mode == IAP_CDC) || (s_boot_mode == IAP_ALL)) {
    MX_USB_DEVICE_Init();
  }
  if ((s_boot_mode == IAP_ETHERNET) || (s_boot_mode == IAP_ALL)) {
    MX_LWIP_Init();
  }

  IAP_servers_start(s_boot_mode);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1) {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    IAP_task();
    identify_blink_poll();
    /* MX_LWIP_Init() only ran for the ethernet modes. */
    if ((s_boot_mode == IAP_ETHERNET) || (s_boot_mode == IAP_ALL)) {
      MX_LWIP_Process();
    }
    HAL_Delay(10);
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_CRSInitTypeDef RCC_CRSInitStruct = {0};

  /** Supply configuration update enable
  */
  HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY);

  /** Configure the main internal regulator output voltage
  */
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  while(!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

  /** Configure LSE Drive Capability
  */
  HAL_PWR_EnableBkUpAccess();
  __HAL_RCC_LSEDRIVE_CONFIG(RCC_LSEDRIVE_MEDIUMLOW);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI48|RCC_OSCILLATORTYPE_HSE
                              |RCC_OSCILLATORTYPE_LSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.LSEState = RCC_LSE_ON;
  RCC_OscInitStruct.HSI48State = RCC_HSI48_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 2;
  RCC_OscInitStruct.PLL.PLLN = 64;
  RCC_OscInitStruct.PLL.PLLP = 2;
  RCC_OscInitStruct.PLL.PLLQ = 2;
  RCC_OscInitStruct.PLL.PLLR = 2;
  RCC_OscInitStruct.PLL.PLLRGE = RCC_PLL1VCIRANGE_3;
  RCC_OscInitStruct.PLL.PLLVCOSEL = RCC_PLL1VCOWIDE;
  RCC_OscInitStruct.PLL.PLLFRACN = 0;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2
                              |RCC_CLOCKTYPE_D3PCLK1|RCC_CLOCKTYPE_D1PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.SYSCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB3CLKDivider = RCC_APB3_DIV2;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_APB2_DIV2;
  RCC_ClkInitStruct.APB4CLKDivider = RCC_APB4_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }

  /** Enable the SYSCFG APB clock
  */
  __HAL_RCC_CRS_CLK_ENABLE();

  /** Configures CRS
  */
  RCC_CRSInitStruct.Prescaler = RCC_CRS_SYNC_DIV1;
  RCC_CRSInitStruct.Source = RCC_CRS_SYNC_SOURCE_USB2;
  RCC_CRSInitStruct.Polarity = RCC_CRS_SYNC_POLARITY_RISING;
  RCC_CRSInitStruct.ReloadValue = __HAL_RCC_CRS_RELOADVALUE_CALCULATE(48000000,1000);
  RCC_CRSInitStruct.ErrorLimitValue = 34;
  RCC_CRSInitStruct.HSI48CalibrationValue = 32;

  HAL_RCCEx_CRSConfig(&RCC_CRSInitStruct);
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

 /* MPU Configuration */

void MPU_Config(void)
{
  MPU_Region_InitTypeDef MPU_InitStruct = {0};

  /* Disables the MPU */
  HAL_MPU_Disable();

  /** Initializes and configures the Region and the memory to be protected
  */
  MPU_InitStruct.Enable = MPU_REGION_ENABLE;
  MPU_InitStruct.Number = MPU_REGION_NUMBER0;
  MPU_InitStruct.BaseAddress = 0x0;
  MPU_InitStruct.Size = MPU_REGION_SIZE_4GB;
  MPU_InitStruct.SubRegionDisable = 0xC7;
  MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL0;
  MPU_InitStruct.AccessPermission = MPU_REGION_NO_ACCESS;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  MPU_InitStruct.IsShareable = MPU_ACCESS_SHAREABLE;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);

  /** Initializes and configures the Region and the memory to be protected
  */
  MPU_InitStruct.Number = MPU_REGION_NUMBER1;
  MPU_InitStruct.BaseAddress = 0x30000000;
  MPU_InitStruct.Size = MPU_REGION_SIZE_128KB;
  MPU_InitStruct.SubRegionDisable = 0x0;
  MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL1;
  MPU_InitStruct.AccessPermission = MPU_REGION_FULL_ACCESS;
  MPU_InitStruct.IsShareable = MPU_ACCESS_NOT_SHAREABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);

  /** Initializes and configures the Region and the memory to be protected
  */
  MPU_InitStruct.Number = MPU_REGION_NUMBER2;
  MPU_InitStruct.BaseAddress = 0x30020000;
  MPU_InitStruct.Size = MPU_REGION_SIZE_256B;
  MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL0;
  MPU_InitStruct.IsShareable = MPU_ACCESS_SHAREABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_BUFFERABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);
  /* Enables the MPU */
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

}

/**
  * @brief  Period elapsed callback in non blocking mode
  * @note   This function is called  when TIM6 interrupt took place, inside
  * HAL_TIM_IRQHandler(). It makes a direct call to HAL_IncTick() to increment
  * a global variable "uwTick" used as application time base.
  * @param  htim : TIM handle
  * @retval None
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  /* USER CODE BEGIN Callback 0 */

  /* USER CODE END Callback 0 */
  if (htim->Instance == TIM6)
  {
    HAL_IncTick();
  }
  /* USER CODE BEGIN Callback 1 */
#if PORTTOOL_ENABLE
  if (htim->Instance == TIM6)
  {
    PortAge_LedTick(HAL_GetTick());
  }
#endif
  /* USER CODE END Callback 1 */
}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
	/* User can add his own implementation to report the HAL error return state */
	__disable_irq();
	while (1) {
	}
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
