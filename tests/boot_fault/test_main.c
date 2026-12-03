/*
 * T1-40: the last fault stop in SRAM4 bytes 24..31 (decision 208), the real
 * IAPServer/boot_fault.c on the host.
 *
 * Checks: a fault before the power-on reset is latched zeroes the whole
 * handoff area first and only writes; a later fault leaves bytes 0..23 (the
 * request record and the published RCC->RSR) alone; the record reads back with
 * its kind and PC; a wrong tag, CRC, kind or a non-zero reserved byte reads as
 * no record; an area zeroed at a cold boot reads as no record.
 */
#include <stdio.h>
#include <string.h>

#include "boot_fault.h"

uint32_t g_handoff_area[8];

static int s_failed;

static void check(int ok, const char *what)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) {
        s_failed++;
    }
}

int main(void)
{
    boot_fault_info_t f;

    /* Power-on: random SRAM4, nothing latched yet. */
    for (unsigned i = 0; i < 8; i++) {
        g_handoff_area[i] = 0xA5A5A5A5u;
    }
    boot_fault_note(BOOT_FAULT_HARD, 0x24000000u, false);
    check(g_handoff_area[0] == 0 && g_handoff_area[1] == 0 && g_handoff_area[2] == 0
          && g_handoff_area[3] == 0 && g_handoff_area[4] == 0 && g_handoff_area[5] == 0,
          "fault before the latch: bytes 0..23 zeroed (no read of unwritten SRAM4)");
    check(boot_fault_last(&f) && f.kind == BOOT_FAULT_HARD && f.pc == 0x24000000u,
          "and the record reads back: HardFault at 0x24000000");
    check((g_handoff_area[7] >> 24) == BOOT_FAULT_TAG && (g_handoff_area[7] & 0xFFu) == 0,
          "meta word: tag 0xFA on top, reserved low byte 0");

    /* Warm: a request record and the published RSR are in place. */
    for (unsigned i = 0; i < 6; i++) {
        g_handoff_area[i] = 0x11110000u + i;
    }
    boot_fault_note(BOOT_FAULT_BUS, 0x08001234u, true);
    int kept = 1;
    for (unsigned i = 0; i < 6; i++) {
        kept = kept && g_handoff_area[i] == 0x11110000u + i;
    }
    check(kept, "fault after the latch: bytes 0..23 untouched");
    check(boot_fault_last(&f) && f.kind == BOOT_FAULT_BUS && f.pc == 0x08001234u,
          "the newer fault replaces the older one");

    boot_fault_note(BOOT_FAULT_WATCHDOG, 0u, true);
    check(boot_fault_last(&f) && f.kind == BOOT_FAULT_WATCHDOG && f.pc == 0u,
          "a watchdog reset is recorded with PC 0");

    /* Damage, one field at a time. */
    const uint32_t pc = g_handoff_area[6], meta = g_handoff_area[7];
    g_handoff_area[6] = pc ^ 1u;
    check(!boot_fault_last(&f) && f.kind == BOOT_FAULT_NONE && f.pc == 0,
          "a changed PC fails the CRC: no record, output zeroed");
    g_handoff_area[6] = pc;
    g_handoff_area[7] = meta ^ 0x01000000u;
    check(!boot_fault_last(&f), "a wrong tag: no record");
    g_handoff_area[7] = meta | 0x01u;
    check(!boot_fault_last(&f), "a non-zero reserved byte: no record");
    g_handoff_area[7] = meta;
    check(boot_fault_last(&f), "restored: the record is back");

    boot_fault_note(9, 0x1234u, true);   /* a kind this build does not know */
    check(!boot_fault_last(&f), "an unknown kind: no record");

    memset(g_handoff_area, 0, sizeof(g_handoff_area));
    check(!boot_fault_last(&f), "the area as the latch leaves it at a cold boot: no record");

    check(strcmp(boot_fault_kind_str(BOOT_FAULT_HARD), "HardFault") == 0
          && strcmp(boot_fault_kind_str(BOOT_FAULT_MEMMANAGE), "MemManage") == 0
          && strcmp(boot_fault_kind_str(BOOT_FAULT_BUS), "BusFault") == 0
          && strcmp(boot_fault_kind_str(BOOT_FAULT_USAGE), "UsageFault") == 0
          && strcmp(boot_fault_kind_str(BOOT_FAULT_WATCHDOG), "Watchdog") == 0
          && strcmp(boot_fault_kind_str(BOOT_FAULT_NONE), "none") == 0
          && strcmp(boot_fault_kind_str(42), "none") == 0,
          "kind names, as pt.run reset.cause puts them on the wire");

    printf("%s\n", s_failed ? "T1-40 FAILED" : "T1-40 passed");
    return s_failed ? 1 : 0;
}
