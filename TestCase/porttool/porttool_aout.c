// porttool_aout.c
//
// Analog Out session: the two analog output terminals, each a DAC channel
// feeding an XTR111 voltage-to-current converter.
//
// Parameters:
//   ch=1,2        which of the two               (default: both)
//   mv=500        one setting for every selected channel  (default 0)
//   mv=1:500,2:1500  or a setting per channel, in millivolts at the DAC
//   period=1000   milliseconds between frames    (default 1000, floor 50)
//
// Frame:
//   !aout t=48213 seq=1 rx=0 miss=0 ch1=500/488/4883 ef1=0 ch2=1500/1465/14648 ef2=0
//
// ch<n> is asked/quantised/microamps. The microamps are computed from the
// XTR111 set resistor, not measured, and assume JP3/JP4 open
// (PORTTOOL-FLOW.md A.5, HARDWARE-FACTS.md AOUT).

#include "porttool.h"
#include "porttool_cmd.h"
#include "port_dac.h"
#include "port_vref.h"

#include "main.h"
#include <stdio.h>

#if PORTTOOL_ENABLE

/* The DAC is fed from VREF+ (VREFBUF, 2.5 V), so a setting can never exceed
 * it; a larger code overflows the 12-bit register and wraps back towards 0. */
#define AOUT_MV_MAX PortDac_VrefMv()

static uint32_t aout_mask = (1U << PORT_AOUT_COUNT) - 1U;
static uint32_t aout_mv[PORT_AOUT_COUNT];
static uint32_t aout_period_ms = 1000U;
static uint32_t aout_due_ms;
static int      aout_inited;

static porttool_echo_t aout_echo;

static void aout_drive(void)
{
    for (int i = 1; i <= PORT_AOUT_COUNT; i++) {
        if ((aout_mask & (1U << (i - 1))) == 0U) { continue; }
        (void)PortDac_SetMv(i, aout_mv[i - 1]);
    }
}

static int aout_apply(const char *args, char *err, uint32_t err_len)
{
    char probe[64];

    uint32_t want_mask   = aout_mask;
    uint32_t want_period = aout_period_ms;
    uint32_t want_mv[PORT_AOUT_COUNT];

    for (int i = 0; i < PORT_AOUT_COUNT; i++) {
        want_mv[i] = aout_mv[i];
    }

    if (!PortCmd_GetChannels(args, probe, sizeof(probe), PORT_AOUT_COUNT, &want_mask,
                             err, err_len)) {
        return 0;
    }

    switch (PortCmd_GetVals(args, "mv", probe, sizeof(probe), PORT_AOUT_COUNT,
                            0U, AOUT_MV_MAX, want_mv)) {
    case PORTCMD_VALS_BAD_PAIRS:
        snprintf(err, err_len,
                 "mv=\"%s\" must be like 1:500,2:1500 - outputs 1..%d, "
                 "0..%lu mV, each output named at most once",
                 probe, PORT_AOUT_COUNT, (unsigned long)AOUT_MV_MAX);
        return 0;
    case PORTCMD_VALS_BAD_ONE:
        snprintf(err, err_len, "mv=\"%s\" must be 0..%lu millivolts",
                 probe, (unsigned long)AOUT_MV_MAX);
        return 0;
    default:
        break;
    }

    if (!PortCmd_GetPeriod(args, probe, sizeof(probe), &want_period, err, err_len)) {
        return 0;
    }

    aout_mask      = want_mask;
    aout_period_ms = want_period;
    for (int i = 0; i < PORT_AOUT_COUNT; i++) {
        aout_mv[i] = want_mv[i];
    }
    return 1;
}

static int aout_start(const char *args, char *err, uint32_t err_len)
{
    if (!aout_apply(args, err, err_len)) {
        return 0;
    }
    if (!aout_inited) {
        /* The DAC's full scale is VREF+, i.e. VREFBUF on this board
         * (HARDWARE-FACTS.md 模拟量). */
        if (!PortVref_Enable()) {
            snprintf(err, err_len,
                     "VREFBUF would not come up, and the DAC's full scale is "
                     "VREF+ - the output would not be the value asked for");
            return 0;
        }
        if (!PortDac_Init()) {
            snprintf(err, err_len, "the DAC would not start");
            return 0;
        }
        aout_inited = 1;
    }
    aout_drive();
    PortTool_EchoReset(&aout_echo);
    aout_due_ms = HAL_GetTick();
    return 1;
}

static int aout_set(const char *args, char *err, uint32_t err_len)
{
    if (!aout_apply(args, err, err_len)) {
        return 0;
    }
    aout_drive();
    return 1;
}

static void aout_stop(void)
{
    /* Back to zero: these drive current into whatever is wired. */
    for (int i = 1; i <= PORT_AOUT_COUNT; i++) {
        aout_mv[i - 1] = 0U;
        (void)PortDac_SetMv(i, 0U);
    }
}

static void aout_tick(uint32_t now_ms)
{
    char body[PORTTOOL_REPLY_MAX];
    uint32_t n;

    if (!PortTool_Due(&aout_due_ms, now_ms, aout_period_ms)) {
        return;
    }

    n = PortTool_EchoNext(&aout_echo, body, sizeof(body));

    for (int i = 1; i <= PORT_AOUT_COUNT; i++) {
        if ((aout_mask & (1U << (i - 1))) == 0U) { continue; }
        uint32_t asked = aout_mv[i - 1];
        /* ef<n>: the XTR111 fault pin's raw level; which level means fault
         * is the plan's to judge (DECISIONS.md 22). */
        PortCmd_Append(body, sizeof(body), &n, " ch%d=%lu/%lu/%lu ef%d=%d",
                       i, (unsigned long)asked,
                       (unsigned long)PortDac_QuantisedMv(asked),
                       (unsigned long)PortDac_ExpectedMicroamps(asked),
                       i, PortDac_FaultLevel(i));
    }

    PortTool_Frame("aout", "%s", body);
}

static void aout_caps(char *out, uint32_t out_len)
{
    char sel[16];
    char mv[48];

    PortCmd_FormatMask(aout_mask, PORT_AOUT_COUNT, sel, sizeof(sel));
    PortCmd_FormatPairs(aout_mv, aout_mask, PORT_AOUT_COUNT, mv, sizeof(mv));
    snprintf(out, out_len, "ch=%s mv=%s period=%lu",
             sel, mv, (unsigned long)aout_period_ms);
}

static void aout_limits(char *out, uint32_t out_len)
{
    snprintf(out, out_len, "ch:1..%u mv:0..%lu period:%lu..",
             (unsigned)PORT_AOUT_COUNT, (unsigned long)AOUT_MV_MAX,
             (unsigned long)PORTTOOL_PERIOD_MIN_MS);
}

porttool_port_t porttool_aout = {
    .name     = "aout",
    .board    = PORTTOOL_BOARD_UPPER,
    .blk      = "D",
    .term     = "D14,D15",
    .terms    = "D14,D15",
    .params   = "ch,mv,period",
    .loop     = PORTTOOL_LOOP_CTRL,
    .channels = PORT_AOUT_COUNT,
    .start    = aout_start,
    .set      = aout_set,
    .stop     = aout_stop,
    .tick     = aout_tick,
    .echo     = &aout_echo,
    .caps     = aout_caps,
    .limits   = aout_limits,
};

#endif /* PORTTOOL_ENABLE */
