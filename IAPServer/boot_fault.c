/*
 * boot_fault.c
 *
 * The last fault stop in SRAM4, decision 208. See boot_fault.h; mirrored byte
 * for byte with OpenPLC_Arduino_PKG/cores/arduino/stm32/boot_fault.c.
 *
 * Plain volatile word accesses and a barrier only: no cache maintenance (a
 * by-address operation on a D-cache nobody has initialised would itself
 * fault), no HAL, no state.
 */

#include "boot_fault.h"

#ifdef BOOT_FAULT_HOST_TEST
#define BOOT_FAULT_BARRIER()  ((void)0)
#else
#include "stm32h7xx.h"
#define BOOT_FAULT_BARRIER()  __DSB()
#endif

#define WORDS_IN_AREA  (BOOT_HANDOFF_SIZE / sizeof(uint32_t))

static volatile uint32_t *area(void)
{
    return (volatile uint32_t *)BOOT_HANDOFF_ADDR;
}

static volatile uint32_t *pc_word(void)
{
    return area() + (BOOT_FAULT_OFFSET / sizeof(uint32_t));
}

static volatile uint32_t *meta_word(void)
{
    return pc_word() + 1;
}

/* CRC-8, polynomial 0x07, over the PC (little-endian) and the kind. */
static uint8_t crc8(uint32_t pc, uint8_t kind)
{
    const uint8_t bytes[5] = {
        (uint8_t)pc, (uint8_t)(pc >> 8), (uint8_t)(pc >> 16), (uint8_t)(pc >> 24), kind,
    };
    uint8_t crc = 0U;

    for (unsigned i = 0U; i < sizeof(bytes); i++) {
        crc ^= bytes[i];
        for (unsigned b = 0U; b < 8U; b++) {
            const uint32_t shifted = (uint32_t)crc << 1;

            crc = (uint8_t)(((crc & 0x80U) != 0U) ? (shifted ^ 0x07U) : shifted);
        }
    }
    return crc;
}

void boot_fault_note(uint8_t kind, uint32_t pc, bool area_written)
{
    if (!area_written) {
        for (unsigned i = 0U; i < WORDS_IN_AREA; i++) {
            area()[i] = 0U;
        }
    }
    *pc_word()   = pc;
    *meta_word() = ((uint32_t)BOOT_FAULT_TAG << 24)
                 | ((uint32_t)crc8(pc, kind) << 16)
                 | ((uint32_t)kind << 8);
    BOOT_FAULT_BARRIER();
}

bool boot_fault_last(boot_fault_info_t *out)
{
    const uint32_t pc   = *pc_word();
    const uint32_t meta = *meta_word();
    const uint8_t  kind = (uint8_t)(meta >> 8);

    out->pc = 0U;
    out->kind = BOOT_FAULT_NONE;
    if (((meta >> 24) != BOOT_FAULT_TAG) || (((meta >> 16) & 0xFFU) != crc8(pc, kind))
        || ((meta & 0xFFU) != 0U) || (kind == BOOT_FAULT_NONE) || (kind > BOOT_FAULT_WATCHDOG)) {
        return false;
    }
    out->pc = pc;
    out->kind = kind;
    return true;
}

const char *boot_fault_kind_str(uint8_t kind)
{
    switch (kind) {
    case BOOT_FAULT_HARD:      return "HardFault";
    case BOOT_FAULT_MEMMANAGE: return "MemManage";
    case BOOT_FAULT_BUS:       return "BusFault";
    case BOOT_FAULT_USAGE:     return "UsageFault";
    case BOOT_FAULT_WATCHDOG:  return "Watchdog";
    default:                   return "none";
    }
}
