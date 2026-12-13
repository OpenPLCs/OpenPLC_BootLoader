// port_rs485.c
//
// Shared USART2 / SP3485EN access - see port_rs485.h.

#include "port_rs485.h"

static UART_HandleTypeDef huart_rs485;

static uint32_t s_rs485_overruns;   /* PortRs485_Overruns */

/* Both directions go through rings that USART2's interrupt fills and empties,
 * so nothing here waits on the line: at 9600 baud a 10-byte line took 10 ms of
 * HAL_UART_Transmit, and a session's reply wait spun for 20 ms - long enough
 * to overflow the Ethernet Rx descriptors (32 frames = 4 ms at 100 Mbit/s) and
 * stall a TCP download to nothing (2026-12-13, decision 254).
 * Sizes are powers of two. RX holds ~44 ms at 115200 between two drains. */
#define RS485_RX_RING 512u
#define RS485_TX_RING 256u

static volatile uint8_t  s_rx[RS485_RX_RING];
static volatile uint32_t s_rx_head, s_rx_tail;   /* head: IRQ writes; tail: reader */
static volatile uint8_t  s_tx[RS485_TX_RING];
static volatile uint32_t s_tx_head, s_tx_tail;   /* head: writer; tail: IRQ */

/* How long SendRaw waits for room when the TX ring is full: a whole ring at
 * 9600 baud is 267 ms. Callers send one short line per period, so it never
 * waits in practice. */
#define RS485_TX_ROOM_MS 300u

uint32_t PortRs485_Overruns(void)
{
    return s_rs485_overruns;
}

void PortRs485_ResetOverruns(void)
{
    s_rs485_overruns = 0u;
}

/* The USART drives PD4 (DE and /RE on one net) itself: high from the start bit
 * of the first byte to the end of the last stop bit, low otherwise. Kept for
 * the callers that bracket a send with it; it has nothing left to do. */
void PortRs485_DriveEnable(int on)
{
    (void)on;
}

int PortRs485_Init(uint32_t baud)
{
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_USART2_CLK_ENABLE();

    HAL_NVIC_DisableIRQ(USART2_IRQn);

    GPIO_InitTypeDef gpio = {0};

    /* PD4 is USART2_DE on AF7, like TX. Until HAL_RS485Ex_Init enables DE the
     * USART holds it low, so the driver stays off and the receiver on. */
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_PULLDOWN;
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;
    gpio.Pin       = PORT_RS485_DIR_PIN;
    HAL_GPIO_Init(PORT_RS485_DIR_PORT, &gpio);

    gpio.Pull = GPIO_NOPULL;
    gpio.Pin  = PORT_RS485_TX_PIN;
    HAL_GPIO_Init(PORT_RS485_DIR_PORT, &gpio);

    /* RO is high-Z while /RE is high: the pull-up makes that read as idle. */
    gpio.Pull = GPIO_PULLUP;
    gpio.Pin  = PORT_RS485_RX_PIN;
    HAL_GPIO_Init(PORT_RS485_DIR_PORT, &gpio);

    huart_rs485.Instance                    = USART2;
    huart_rs485.Init.BaudRate               = baud;
    huart_rs485.Init.WordLength             = UART_WORDLENGTH_8B;
    huart_rs485.Init.StopBits               = UART_STOPBITS_1;
    huart_rs485.Init.Parity                 = UART_PARITY_NONE;
    huart_rs485.Init.Mode                   = UART_MODE_TX_RX;
    huart_rs485.Init.HwFlowCtl              = UART_HWCONTROL_NONE;
    huart_rs485.Init.OverSampling           = UART_OVERSAMPLING_16;
    huart_rs485.Init.OneBitSampling         = UART_ONE_BIT_SAMPLE_DISABLE;
    huart_rs485.Init.ClockPrescaler         = UART_PRESCALER_DIV1;
    huart_rs485.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;

    s_rs485_overruns = 0u;
    s_rx_head = s_rx_tail = 0u;
    s_tx_head = s_tx_tail = 0u;
    /* DE active high; no extra assertion / deassertion time: the SP3485 turns
     * round in well under one bit at 115200. */
    if (HAL_RS485Ex_Init(&huart_rs485, UART_DE_POLARITY_HIGH, 0u, 0u) != HAL_OK) {
        return 0;
    }

    (void)HAL_UARTEx_SetTxFifoThreshold(&huart_rs485, UART_TXFIFO_THRESHOLD_1_8);
    (void)HAL_UARTEx_SetRxFifoThreshold(&huart_rs485, UART_RXFIFO_THRESHOLD_1_8);
    (void)HAL_UARTEx_EnableFifoMode(&huart_rs485);

    USART2->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF;
    USART2->CR1 |= USART_CR1_RXNEIE_RXFNEIE;
    USART2->CR3 |= USART_CR3_EIE;
    /* Same level as the console (UART4, porttool.c): below the tick. */
    HAL_NVIC_SetPriority(USART2_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    return 1;
}

/* Queues the bytes and returns: the interrupt sends them. 0 (HAL_OK) when all
 * were queued, 3 (HAL_TIMEOUT) when the ring stayed full past RS485_TX_ROOM_MS. */
int PortRs485_SendRaw(const uint8_t *data, uint16_t len)
{
    uint32_t t0 = HAL_GetTick();

    if (huart_rs485.Instance == NULL) {
        return (int)HAL_ERROR;
    }
    for (uint16_t i = 0; i < len; i++) {
        uint32_t next = (s_tx_head + 1u) & (RS485_TX_RING - 1u);

        while (next == s_tx_tail) {
            if ((HAL_GetTick() - t0) > RS485_TX_ROOM_MS) {
                return (int)HAL_TIMEOUT;
            }
        }
        s_tx[s_tx_head] = data[i];
        s_tx_head = next;
        USART2->CR1 |= USART_CR1_TXEIE_TXFNFIE;
    }
    return (int)HAL_OK;
}

/* DE is the USART's (see PortRs485_DriveEnable), so this is SendRaw. */
int PortRs485_Send(const uint8_t *data, uint16_t len)
{
    return PortRs485_SendRaw(data, len);
}

int PortRs485_RecvByte(uint8_t *out)
{
    if (s_rx_tail == s_rx_head) {
        return 0;
    }
    if (out != NULL) {
        *out = s_rx[s_rx_tail];
    }
    s_rx_tail = (s_rx_tail + 1u) & (RS485_RX_RING - 1u);
    return 1;
}

#if PORTTOOL_ENABLE
/* Only the port tool enables this interrupt. Defined only there, or the
 * vector table would pull it and both rings into the bootloader. */

/* Errors are cleared first (an ORE left latched stops reception), then every
 * byte in the RX FIFO goes to the ring and the TX FIFO is refilled. A full RX
 * ring counts as an overrun, as the reader was late either way. */
void USART2_IRQHandler(void)
{
    uint32_t isr = USART2->ISR;

    if ((isr & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE)) != 0u) {
        USART2->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF;
        if ((isr & USART_ISR_ORE) != 0u) {
            s_rs485_overruns++;
        }
    }
    while ((USART2->ISR & USART_ISR_RXNE_RXFNE) != 0u) {
        uint8_t b = (uint8_t)(USART2->RDR & 0xFFu);
        uint32_t next = (s_rx_head + 1u) & (RS485_RX_RING - 1u);

        if (next == s_rx_tail) {
            s_rs485_overruns++;
        } else {
            s_rx[s_rx_head] = b;
            s_rx_head = next;
        }
    }
    if ((USART2->CR1 & USART_CR1_TXEIE_TXFNFIE) != 0u) {
        while (((USART2->ISR & USART_ISR_TXE_TXFNF) != 0u) && (s_tx_tail != s_tx_head)) {
            USART2->TDR = s_tx[s_tx_tail];
            s_tx_tail = (s_tx_tail + 1u) & (RS485_TX_RING - 1u);
        }
        if (s_tx_tail == s_tx_head) {
            USART2->CR1 &= ~USART_CR1_TXEIE_TXFNFIE;
        }
    }
}
#endif /* PORTTOOL_ENABLE */
