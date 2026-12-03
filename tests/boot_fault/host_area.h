/* Forced in front of boot_fault.c and the test: the SRAM4 handoff area is a
 * plain array on the host (BOOT_HANDOFF_ADDR is #ifndef'd for this). */
#ifndef HOST_AREA_H_
#define HOST_AREA_H_

#include <stdint.h>

extern uint32_t g_handoff_area[8];
#define BOOT_HANDOFF_ADDR ((uintptr_t)g_handoff_area)

#endif
