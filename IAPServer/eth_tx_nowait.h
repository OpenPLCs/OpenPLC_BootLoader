/*
 * eth_tx_nowait.h
 *
 * Ethernet transmit that does not wait for the DMA. The CubeMX output
 * function (LWIP/Target/ethernetif.c, low_level_output) calls
 * HAL_ETH_Transmit, which returns only after the frame is on the wire: the CPU
 * idles ~120 us per full frame. Replacing netif->linkoutput from USER CODE
 * keeps the generated file as CubeMX writes it.
 *
 * Measured 2026-12-13 on the fixture image, same sizes otherwise: TCP upload
 * 7.9 -> 10.1 MB/s (decision 254 in $PROD/docs/tables/DECISIONS.md).
 */

#ifndef ETH_TX_NOWAIT_H_
#define ETH_TX_NOWAIT_H_

#include "lwip/netif.h"

/* Points the interface's linkoutput here. Call once, after netif_add()
 * (MX_LWIP_Init, USER CODE 3). */
void EthTxNoWait_Install(struct netif *netif);

/* Gives back to lwIP the frames the DMA has finished with. Call every
 * superloop pass (MX_LWIP_Process, USER CODE 4_1); sending also calls it. */
void EthTxNoWait_Release(void);

#endif /* ETH_TX_NOWAIT_H_ */
