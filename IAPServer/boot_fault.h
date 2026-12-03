/*
 * boot_fault.h
 *
 * The last fault stop, kept in bytes 24..31 of the SRAM4 handoff area: it
 * survives the reset button, not a power cut (decision 208). Written by the
 * bootloader, the fixture image and the application alike. Layout and rules:
 * $PROD/docs/modules/M1/BOOT-SEQUENCE.md, "最后一次故障".
 *
 * Mirrored byte for byte between OpenPLC_BootLoader/IAPServer/ and
 * OpenPLC_Arduino_PKG/cores/arduino/stm32/ (mirror 23 in
 * $PROD/docs/repo/ARCHITECTURE.md, checked by P2).
 *
 * Everything here may run inside a fault handler before main() has set up
 * .data and .bss, so it keeps no state of its own: the record is all there is.
 */

#ifndef BOOT_FAULT_H_
#define BOOT_FAULT_H_

#include <stdbool.h>
#include <stdint.h>

#include "IAP_boot_handoff.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BOOT_FAULT_OFFSET   24U      /* in the handoff area, after the published RCC->RSR */
#define BOOT_FAULT_TAG      0xFAU    /* top byte of the meta word */

/* Stored in the record: never renumber, only append. */
typedef enum {
    BOOT_FAULT_NONE      = 0,
    BOOT_FAULT_HARD      = 1,
    BOOT_FAULT_MEMMANAGE = 2,
    BOOT_FAULT_BUS       = 3,
    BOOT_FAULT_USAGE     = 4,
    BOOT_FAULT_WATCHDOG  = 5,   /* the application was reset by IWDG / WWDG */
} boot_fault_kind_t;

typedef struct {
    uint32_t pc;      /* the stacked PC of the fault; 0 for a watchdog reset */
    uint8_t  kind;    /* boot_fault_kind_t */
} boot_fault_info_t;

/* Records a fault stop. area_written: false when SRAM4 may not have been
 * written since power-on (a power-on reset not yet latched by the
 * bootloader's main()); the whole handoff area is then zeroed first, since
 * reading never-written SRAM4 raises an ECC BusFault. Only writes. */
void boot_fault_note(uint8_t kind, uint32_t pc, bool area_written);

/* The last fault stop since power-on; false (and *out zeroed) when none. */
bool boot_fault_last(boot_fault_info_t *out);

/* "HardFault", "MemManage", "BusFault", "UsageFault", "Watchdog", or "none". */
const char *boot_fault_kind_str(uint8_t kind);

#ifdef __cplusplus
}
#endif

#endif /* BOOT_FAULT_H_ */
