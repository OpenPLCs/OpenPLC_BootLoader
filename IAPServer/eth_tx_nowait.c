/*
 * eth_tx_nowait.c
 *
 * See eth_tx_nowait.h. The frame's pbuf is held (pbuf_ref) while the DMA owns
 * it; HAL_ETH_ReleaseTxPacket hands it to HAL_ETH_TxFreeCallback
 * (ethernetif.c, USER CODE), which frees it. No ETH interrupt is used: release
 * is polled from the superloop and from the next send.
 *
 * lwIP does not rewrite a segment the driver still holds: tcp_output_segment
 * skips a retransmission while the pbuf's ref is above 1.
 *
 * No free descriptor: ERR_MEM at once, never a wait. tcp_output leaves the
 * segment on pcb->unsent and sends it on the next tcp_output (the next ACK in,
 * or the fast timer); an empty ACK is flagged and sent again the same way.
 * Waiting here instead held the superloop for up to 20 ms whenever TCP pushed
 * a whole 44-segment window at 16 descriptors (mirror mode, 2026-12-13) -
 * five times what the Rx descriptors last at full rate (decision 254). A UDP
 * datagram or ARP reply meeting a full queue is dropped; both are retried by
 * their senders.
 */

#include "eth_tx_nowait.h"

#include "main.h"
#include "lwip/pbuf.h"

/* Both live in the generated ethernetif.c; TxConfig carries the checksum and
 * CRC settings low_level_init gave it. */
extern ETH_HandleTypeDef heth;
extern ETH_TxPacketConfig TxConfig;

static err_t eth_tx_nowait_output(struct netif *netif, struct pbuf *p)
{
    ETH_BufferTypeDef buf[ETH_TX_DESC_CNT];
    uint32_t i = 0U;

    (void)netif;

    for (struct pbuf *q = p; q != NULL; q = q->next) {
        if (i >= ETH_TX_DESC_CNT) {
            return ERR_IF;
        }
        buf[i].buffer = (uint8_t *)q->payload;
        buf[i].len = q->len;
        buf[i].next = NULL;
        if (i > 0U) {
            buf[i - 1U].next = &buf[i];
        }
        i++;
    }

    TxConfig.Length = p->tot_len;
    TxConfig.TxBuffer = buf;
    TxConfig.pData = p;

    pbuf_ref(p);
    HAL_ETH_ReleaseTxPacket(&heth);
    if (HAL_ETH_Transmit_IT(&heth, &TxConfig) != HAL_OK) {
        pbuf_free(p);
        return ERR_MEM;
    }
    return ERR_OK;
}

void EthTxNoWait_Install(struct netif *netif)
{
    netif->linkoutput = eth_tx_nowait_output;
}

void EthTxNoWait_Release(void)
{
    HAL_ETH_ReleaseTxPacket(&heth);
}
