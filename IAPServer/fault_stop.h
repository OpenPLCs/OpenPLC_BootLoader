/*
 * fault_stop.h
 *
 * The fault stop every image ends in (decision 208): outputs to their safe
 * state, LED3 blinking the fault pattern, and nothing else until somebody
 * presses RESET or cuts the power. Never resets by itself.
 * $PROD/docs/modules/M1/BOOT-SEQUENCE.md, "故障停机".
 *
 * Mirrored byte for byte between OpenPLC_BootLoader/IAPServer/ and
 * OpenPLC_Arduino_PKG/cores/arduino/stm32/ (mirror 23 in
 * $PROD/docs/repo/ARCHITECTURE.md, checked by P2).
 */

#ifndef FAULT_STOP_H_
#define FAULT_STOP_H_

#ifdef __cplusplus
extern "C" {
#endif

/* Registers only: safe from a fault handler, even before main(). */
void fault_stop(void) __attribute__((noreturn));

#ifdef __cplusplus
}
#endif

#endif /* FAULT_STOP_H_ */
