// port_rs485.h
//
// USART2 / SP3485EN access for the port tool: the pin map and the direction
// handling.
//
// Half duplex: PD4 drives /RE and DE as one net (Hardware/Production/
// UpperDeck/netlist.ipc:497-498), so the board cannot hear itself; a second
// device is required. PD4 is USART2_DE (AF7): the USART switches direction
// itself, exactly around each transmission. Both directions are buffered and
// interrupt driven (USART2_IRQHandler, port tool builds only), so no call here
// waits on the line.

#ifndef TESTCASE_COMMON_PORT_RS485_H_
#define TESTCASE_COMMON_PORT_RS485_H_

#include "main.h"
#include <stdint.h>

#define PORT_RS485_DEFAULT_BAUD 115200U

#define PORT_RS485_DIR_PORT     GPIOD
#define PORT_RS485_DIR_PIN      GPIO_PIN_4
#define PORT_RS485_TX_PIN       GPIO_PIN_5
#define PORT_RS485_RX_PIN       GPIO_PIN_6

/* Configures PD4 (DE), PD5, PD6 and USART2 at `baud`, 8N1, empties both rings
 * and enables USART2's interrupt.
 * Returns 0 if HAL_UART_Init failed. Callers that want to exercise PD4/PD5 as
 * plain GPIO must do it before this, while they are still not muxed to AF. */
int PortRs485_Init(uint32_t baud);

/* No-op: the USART drives DE itself. Kept for the callers that bracket a send. */
void PortRs485_DriveEnable(int on);

/* Queues the bytes for the interrupt to send and returns. HAL_OK, or
 * HAL_TIMEOUT when the ring stayed full for 300 ms. */
int PortRs485_SendRaw(const uint8_t *data, uint16_t len);

/* Same as PortRs485_SendRaw: direction is the USART's. */
int PortRs485_Send(const uint8_t *data, uint16_t len);

/* Takes one byte from the receive ring: 1 if one was waiting, 0 otherwise.
 * Never blocks. */
int PortRs485_RecvByte(uint8_t *out);

/* Overruns since PortRs485_Init (the USART's, or a full receive ring): tells
 * "the reader was late" from "the pair is dead". */
uint32_t PortRs485_Overruns(void);

/* Zeroes that counter, at session start. */
void PortRs485_ResetOverruns(void);

#endif /* TESTCASE_COMMON_PORT_RS485_H_ */
