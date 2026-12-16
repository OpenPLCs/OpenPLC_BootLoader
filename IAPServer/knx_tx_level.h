/*
 * knx_tx_level.h
 *
 * Which level on KNX_TX (PB14) is the TP1 idle state. The one place that
 * decides it: safe_outputs.c (boot), fault_stop.c (fault stop) and the
 * fixture's KNX bit engine (TestCase/KNX/knx_test.c) all take it from here.
 *
 *   KNX_TX_IDLE_HIGH 0 (default) - the released circuit: PB14 -> U12 (TLP2362,
 *     inverting) -> STKNX pin 24. PB14 low = idle, a 35 us high pulse = logic 0.
 *   KNX_TX_IDLE_HIGH 1 - the TX circuit under test (2026-12-16): one more
 *     inverting stage after U12. PB14 high = idle, a 35 us low pulse = logic 0.
 *
 * Only the fixture firmware is built with 1 so far (start.sh fixture
 * --define KNX_TX_IDLE_HIGH=1); the bootloader proper, the board package's
 * KNX stack and its fault_stop copy follow once the hardware revision is
 * final. $PROD/docs/hardware/HARDWARE-FACTS.md, KNX interface section.
 * The receive side (PA10) is the same on both.
 */
#ifndef KNX_TX_LEVEL_H_
#define KNX_TX_LEVEL_H_

#ifndef KNX_TX_IDLE_HIGH
#define KNX_TX_IDLE_HIGH 0
#endif

#if (KNX_TX_IDLE_HIGH != 0) && (KNX_TX_IDLE_HIGH != 1)
#error "KNX_TX_IDLE_HIGH must be 0 (idle low) or 1 (idle high)"
#endif

/* KNX_TX's idle level, 0 or 1; the active pulse is the other one. */
#define KNX_TX_IDLE_LEVEL    ((unsigned) KNX_TX_IDLE_HIGH)

#endif /* KNX_TX_LEVEL_H_ */
