// porttool_ain.c
//
// Analog In session: the two analog input terminals, plus the reference the
// readings are taken against. Also holds the ADC-read session it shares with
// temp (porttool_adc.h).
//
// Parameters:
//   ch=1,2       which of the two          (default: both)
//   period=500   milliseconds between frames  (default 500, floor 50)
//
// Frame:
//   !ain t=48213 seq=1 rx=0 miss=0 vdda=3287 ok=1 ch1=21850/2071 ch2=530/50
//
// ch<n> is raw/millivolts at the MCU pin; the PC scales it to the terminal,
// since the range is a jumper this firmware cannot read.
//
// ok=0 means VDDA was not plausible and every reading is meaningless; they are
// still reported, for diagnosis (PORTTOOL-FLOW.md A.5).

#include "porttool.h"
#include "porttool_adc.h"
#include "porttool_cmd.h"
#include "port_adc.h"
#include "port_vref.h"

#include "main.h"
#include <stdio.h>

#if PORTTOOL_ENABLE

/* ---- The shared ADC-read session --------------------------------------- */

int PortAdcSession_Apply(porttool_adc_t *s, const char *args, char *err, uint32_t err_len)
{
    char probe[64];

    uint32_t want_mask   = s->mask;
    uint32_t want_period = s->period_ms;

    if (!PortCmd_GetChannels(args, probe, sizeof(probe), s->count, &want_mask,
                             err, err_len) ||
        !PortCmd_GetPeriod(args, probe, sizeof(probe), &want_period, err, err_len)) {
        return 0;
    }

    s->mask      = want_mask;
    s->period_ms = want_period;
    return 1;
}

int PortAdcSession_Start(porttool_adc_t *s, const char *args, char *err, uint32_t err_len)
{
    if (!PortAdcSession_Apply(s, args, err, err_len)) {
        return 0;
    }

    if (!s->inited) {
        /* VREFBUF first: the board has no reference chip
         * (HARDWARE-FACTS.md 模拟量). */
        if (!PortVref_Enable()) {
            snprintf(err, err_len,
                     "VREFBUF would not come up, so there is no reference to "
                     "measure against and every reading would be meaningless");
            return 0;
        }
        if (!PortAdc_Init()) {
            snprintf(err, err_len, "the ADC would not start");
            return 0;
        }
        s->inited = 1;
    }

    PortTool_EchoReset(&s->echo);
    s->due_ms = HAL_GetTick();
    return 1;
}

void PortAdcSession_Stop(void)
{
}

void PortAdcSession_Fields(const porttool_adc_t *s, char *out, uint32_t out_len, uint32_t *n)
{
    char val[32];

    PortCmd_Append(out, out_len, n, "vdda=%lu ok=%d",
                   (unsigned long)PortAdc_VddaMv(), PortAdc_VddaTrusted());
    for (int i = 1; i <= (int)s->count; i++) {
        if ((s->mask & (1U << (i - 1))) == 0U) { continue; }
        /* A failed read is not left out: a missing channel would read as
         * "not selected". */
        PortCmd_Append(out, out_len, n, " ch%d=%s", i,
                       s->read(i, val, sizeof(val)) ? val : "fail");
    }
}

void PortAdcSession_Tick(porttool_adc_t *s, uint32_t now_ms)
{
    char body[PORTTOOL_REPLY_MAX];
    uint32_t n;

    if (!PortTool_Due(&s->due_ms, now_ms, s->period_ms)) {
        return;
    }

    n = PortTool_EchoNext(&s->echo, body, sizeof(body));
    PortCmd_Append(body, sizeof(body), &n, " ");
    PortAdcSession_Fields(s, body, sizeof(body), &n);

    PortTool_Frame(s->name, "%s", body);
}

void PortAdcSession_Caps(const porttool_adc_t *s, char *out, uint32_t out_len)
{
    char sel[16];

    PortCmd_FormatMask(s->mask, s->count, sel, sizeof(sel));
    snprintf(out, out_len, "ch=%s period=%lu", sel, (unsigned long)s->period_ms);
}

void PortAdcSession_Limits(const porttool_adc_t *s, char *out, uint32_t out_len)
{
    snprintf(out, out_len, "ch:1..%u period:%lu..",
             (unsigned)s->count, (unsigned long)PORTTOOL_PERIOD_MIN_MS);
}

/* ---- The ain port ------------------------------------------------------ */

static int ain_read(int ch, char *out, uint32_t out_len)
{
    uint32_t raw = 0, mv = 0;

    if (!PortAdc_ReadAin(ch, &raw, &mv)) {
        return 0;
    }
    snprintf(out, out_len, "%lu/%lu", (unsigned long)raw, (unsigned long)mv);
    return 1;
}

static porttool_adc_t ain = {
    .name      = "ain",
    .count     = PORT_AIN_COUNT,
    .read      = ain_read,
    .mask      = (1U << PORT_AIN_COUNT) - 1U,
    .period_ms = 500U,
};

static int ain_start(const char *args, char *err, uint32_t err_len)
{
    return PortAdcSession_Start(&ain, args, err, err_len);
}

static int ain_set(const char *args, char *err, uint32_t err_len)
{
    return PortAdcSession_Apply(&ain, args, err, err_len);
}

static void ain_tick(uint32_t now_ms)
{
    PortAdcSession_Tick(&ain, now_ms);
}

static void ain_caps(char *out, uint32_t out_len)
{
    PortAdcSession_Caps(&ain, out, out_len);
}

static void ain_limits(char *out, uint32_t out_len)
{
    PortAdcSession_Limits(&ain, out, out_len);
}

porttool_port_t porttool_ain = {
    .name     = "ain",
    .board    = PORTTOOL_BOARD_UPPER,
    .blk      = "D",
    .term     = "D12,D13",
    /* Per channel: the two terminals are different ranges. */
    .terms    = "D12,D13",
    .params   = "ch,period",
    .loop     = PORTTOOL_LOOP_CTRL,
    .channels = PORT_AIN_COUNT,
    .start    = ain_start,
    .set      = ain_set,
    .stop     = PortAdcSession_Stop,
    .tick     = ain_tick,
    .echo     = &ain.echo,
    .caps     = ain_caps,
    .limits   = ain_limits,
};

#endif /* PORTTOOL_ENABLE */
