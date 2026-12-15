// port_rtc.h
//
// The one place every firmware caller reads the RTC calendar, so the STM32H7
// RTC shadow registers can never leave the clock stuck (TODO #122).
//
// Background (RM0433, "Reading the calendar"): with BYPSHAD=0 the calendar is
// read through shadow registers copied from the running counter every two
// RTCCLK periods. Reading RTC_SSR or RTC_TR locks the shadows until RTC_DR is
// read; while locked they are not refreshed. Any reader that touches TR or SSR
// without then reading DR -- in this firmware or from outside, e.g. an SWD probe
// watching RTC_TR -- freezes them, and every later read returns the same time
// until DR is read or the part is reset. That matches what was seen on the
// bench (2026-11-30, 2026-12-01): the clock stuck, one SWD read of RTC_DR moved
// it once, a reset cured it.
//
// The fix stays inside each read and leaves no state behind: read DR first
// (releases a lock whoever left it), wait for a fresh shadow copy (RSF), then
// read time before date. BYPSHAD is not used: it lives in the backup domain and
// would outlive the fixture image into the customer's app after step 6.
#ifndef PORT_RTC_H
#define PORT_RTC_H

#include "rtc.h"   /* hrtc, RTC_TimeTypeDef, RTC_DateTypeDef, HAL_RTC_* */

/* Reads the calendar into BIN-format structures, from shadows refreshed for
 * this read. The caller must have brought the RTC up (MX_RTC_Init). */
static inline void PortRtc_ReadConsistent(RTC_TimeTypeDef *t, RTC_DateTypeDef *d)
{
    RTC_DateTypeDef unlock;

    (void)HAL_RTC_GetDate(&hrtc, &unlock, RTC_FORMAT_BIN);   /* reads DR: releases a lock */
    (void)HAL_RTC_WaitForSynchro(&hrtc);                      /* clears RSF, waits for a fresh copy */
    (void)HAL_RTC_GetTime(&hrtc, t, RTC_FORMAT_BIN);          /* SSR, TR: locks ... */
    (void)HAL_RTC_GetDate(&hrtc, d, RTC_FORMAT_BIN);          /* ... DR: unlocks */
}

#endif /* PORT_RTC_H */
