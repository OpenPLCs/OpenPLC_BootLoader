// porttool_adc.h
//
// The ADC-read session behind the ain and temp ports (porttool_ain.c,
// porttool_temp.c): the same parameters, start gate and frame; each port
// supplies its channel count, default period and how one channel reads.
//
// Parameters:
//   ch=1,2       which channels to report     (default: all)
//   period=<ms>  milliseconds between frames  (default per port, floor 50)
//
// Frame:
//   !<name> t=48213 seq=1 rx=0 miss=0 vdda=3287 ok=1 ch1=<a>/<b> ch2=fail

#ifndef TESTCASE_PORTTOOL_PORTTOOL_ADC_H_
#define TESTCASE_PORTTOOL_PORTTOOL_ADC_H_

#include "porttool.h"

#include <stdint.h>

typedef struct {
    const char *name;      /* the frame's port name */
    uint32_t    count;     /* channels */
    /* One channel (1-based) as "<a>/<b>" into out; 0 when the read failed. */
    int       (*read)(int ch, char *out, uint32_t out_len);

    uint32_t    mask;      /* initialise to all channels */
    uint32_t    period_ms; /* initialise to the port's default */
    uint32_t    due_ms;
    int         inited;
    porttool_echo_t echo;
} porttool_adc_t;

int  PortAdcSession_Apply(porttool_adc_t *s, const char *args, char *err, uint32_t err_len);

/* Applies args, brings VREFBUF and the ADC up once, restarts the counter. */
int  PortAdcSession_Start(porttool_adc_t *s, const char *args, char *err, uint32_t err_len);

/* Nothing is driven, so nothing to put back. */
void PortAdcSession_Stop(void);

void PortAdcSession_Tick(porttool_adc_t *s, uint32_t now_ms);

/* Appends "vdda=<mV> ok=<0|1>" and " ch<n>=..." for the selected channels. */
void PortAdcSession_Fields(const porttool_adc_t *s, char *out, uint32_t out_len, uint32_t *n);

void PortAdcSession_Caps(const porttool_adc_t *s, char *out, uint32_t out_len);
void PortAdcSession_Limits(const porttool_adc_t *s, char *out, uint32_t out_len);

#endif /* TESTCASE_PORTTOOL_PORTTOOL_ADC_H_ */
