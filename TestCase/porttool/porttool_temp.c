// porttool_temp.c
//
// Board temperature session: the two LM50 sensors, one on the short-circuit
// protection and one on the high-side FETs. Runs on the ADC-read session it
// shares with ain (porttool_adc.h).
//
// Parameters:
//   ch=1,2       which of the two             (default: both)
//   period=1000  milliseconds between frames  (default 1000, floor 50)
//
// Frame:
//   !temp t=48213 seq=1 rx=0 miss=0 vdda=3287 ok=1 ch1=738/238 ch2=751/251
//
// ch<n> is millivolts/deci-degrees (integer, drift still visible). A session of
// its own so it can watch the DO drivers heat while dout drives them.

#include "porttool.h"
#include "porttool_adc.h"
#include "port_adc.h"

#include <stdio.h>

#if PORTTOOL_ENABLE

static int temp_read(int ch, char *out, uint32_t out_len)
{
    uint32_t mv = 0;
    int32_t decic = 0;

    if (!PortAdc_ReadTemp(ch, &mv, &decic)) {
        return 0;
    }
    snprintf(out, out_len, "%lu/%ld", (unsigned long)mv, (long)decic);
    return 1;
}

static porttool_adc_t temp = {
    .name      = "temp",
    .count     = PORT_TEMP_COUNT,
    .read      = temp_read,
    .mask      = (1U << PORT_TEMP_COUNT) - 1U,
    .period_ms = 1000U,
};

static int temp_start(const char *args, char *err, uint32_t err_len)
{
    return PortAdcSession_Start(&temp, args, err, err_len);
}

static int temp_set(const char *args, char *err, uint32_t err_len)
{
    return PortAdcSession_Apply(&temp, args, err, err_len);
}

static void temp_tick(uint32_t now_ms)
{
    PortAdcSession_Tick(&temp, now_ms);
}

static void temp_caps(char *out, uint32_t out_len)
{
    PortAdcSession_Caps(&temp, out, out_len);
}

static void temp_limits(char *out, uint32_t out_len)
{
    PortAdcSession_Limits(&temp, out, out_len);
}

/* One reading of the selected sensors, the session frame's fields without the
 * echo counters: what the aging mode judges (PORTTOOL-FLOW.md C.3.9). */
void PortTemp_RunRead(const char *args, char *out, uint32_t len)
{
    char err[PORTTOOL_REPLY_MAX];
    uint32_t n = 0;

    if (!temp_start(args != NULL ? args : "", err, sizeof(err))) {
        snprintf(out, len, "ok=0 err=\"%s\"", err);
        return;
    }
    PortAdcSession_Fields(&temp, out, len, &n);
}

porttool_port_t porttool_temp = {
    .name     = "temp",
    .board    = PORTTOOL_BOARD_LOWER,
    .blk      = "-",
    .term     = "-",          /* on-board sensors, no terminal */
    /* Names the sensors, which have no terminal. */
    .terms    = "SC-protect,HS-switch",
    .params   = "ch,period",
    .loop     = PORTTOOL_LOOP_CTRL,
    .channels = PORT_TEMP_COUNT,
    .start    = temp_start,
    .set      = temp_set,
    .stop     = PortAdcSession_Stop,
    .tick     = temp_tick,
    .echo     = &temp.echo,
    .caps     = temp_caps,
    .limits   = temp_limits,
};

#endif /* PORTTOOL_ENABLE */
