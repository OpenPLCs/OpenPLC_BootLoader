/*
******************************************************************************
**  Linker script for the PORT TOOL image only - NOT the bootloader.
**
**  Identical to STM32H743IIKX_FLASH.ld except for the FLASH region: this one
**  gets the whole 2048K. See the comment on that region below for why, and
**  ⚠️ for why an image built with it must never be flashed as a bootloader.
**
**  Keep every other region in step with STM32H743IIKX_FLASH.ld. The SRAM4
**  carve-out in particular is mirrored in the Arduino core's ldscript.ld.
******************************************************************************
*/

/*
******************************************************************************
**
**  File        : LinkerScript.ld
**
**  Author      : STM32CubeIDE
**
**  Abstract    : Linker script for STM32H7 series
**                2048Kbytes FLASH and 1056Kbytes RAM
**
**                Set heap size, stack size and stack location according
**                to application requirements.
**
**                Set memory bank area and size if external memory is used.
**
**  Target      : STMicroelectronics STM32
**
**  Distribution: The file is distributed as is, without any warranty
**                of any kind.
**
*****************************************************************************
** @attention
**
** Copyright (c) 2024 STMicroelectronics.
** All rights reserved.
**
** This software is licensed under terms that can be found in the LICENSE file
** in the root directory of this software component.
** If no LICENSE file comes with this software, it is provided AS-IS.
**
****************************************************************************
*/

/* Entry Point */
ENTRY(Reset_Handler)

/* Highest address of the user mode stack */
_estack = ORIGIN(RAM_D1) + LENGTH(RAM_D1);    /* end of RAM */
/* Generate a link error if heap and stack don't fit into RAM */
_Min_Heap_Size = 0x1000;      /* required amount of heap  */
_Min_Stack_Size = 0x2000; /* required amount of stack */

/* Specify the memory areas */
MEMORY
{
  /* The whole 2048K, because this image is not a bootloader.
     
     The port tool is written by ST-Link over the entire device and never
     travels through IAP, so none of the reasons the bootloader's script
     stops at 128K applies to it: there is no application at 0x08020000 to
     avoid overwriting and no signed-image size to fit. Bounding it here would only mean the tool has
     to stay small for a reason that belongs to a different image - which is
     what happened on 2026-09-08, when the tool overflowed a limit it was
     never subject to.

     ⚠️ Anything built with this script MUST NOT be flashed as a bootloader.
     It can extend past 0x08020000 and would take the application with it.
     build_image.py names the two images apart for this reason,
     and the tool image carries a deliberate #warning.

     Which script a build gets is chosen by PLC_LD_SCRIPT - see
     docs/design/CUBEMX-RULES.md. */
  FLASH (rx)     : ORIGIN = 0x08000000, LENGTH = 2048K
  DTCMRAM (xrw)  : ORIGIN = 0x20000000, LENGTH = 128K
  RAM_D1 (xrw)   : ORIGIN = 0x24000000, LENGTH = 512K
  RAM_D2 (xrw)   : ORIGIN = 0x30000000, LENGTH = 288K
  /* First 32 bytes of SRAM4 are carved out of the region on purpose: they hold
     the boot-mode handoff record (see IAPServer/IAP_boot_handoff.h). Because the
     address is outside every MEMORY region the linker cannot place anything
     there, in this image or any future one -- a guarantee, not a convention.
     Keep this identical to the Arduino core's variants/.../ldscript.ld.
     The next 4096 bytes are the boot log, carved out the same way: see
     $PROD/docs/modules/M1/BOOT-LOG.md. */
  RAM_D3 (xrw)   : ORIGIN = 0x38001020, LENGTH = 64K - 32 - 4096
  ITCMRAM (xrw)  : ORIGIN = 0x00000000, LENGTH = 64K
}

/* Define output sections */
SECTIONS
{
  /* The startup code goes first into FLASH */
  .isr_vector :
  {
    . = ALIGN(4);
    KEEP(*(.isr_vector)) /* Startup code */
    . = ALIGN(4);
  } >FLASH

  /* The program code and other data goes into FLASH */
  .text :
  {
    . = ALIGN(4);
    *(.text)           /* .text sections (code) */
    *(.text*)          /* .text* sections (code) */
    *(.glue_7)         /* glue arm to thumb code */
    *(.glue_7t)        /* glue thumb to arm code */
    *(.eh_frame)

    KEEP (*(.init))
    KEEP (*(.fini))

    . = ALIGN(4);
    _etext = .;        /* define a global symbols at end of code */
  } >FLASH

  /* Constant data goes into FLASH */
  .rodata :
  {
    . = ALIGN(4);
    *(.rodata)         /* .rodata sections (constants, strings, etc.) */
    *(.rodata*)        /* .rodata* sections (constants, strings, etc.) */
    . = ALIGN(4);
  } >FLASH

  .ARM.extab (READONLY) : /* The READONLY keyword is only supported in GCC11 and later, remove it if using GCC10 or earlier. */
  {
    *(.ARM.extab* .gnu.linkonce.armextab.*)
  } >FLASH
  .ARM (READONLY) : /* The READONLY keyword is only supported in GCC11 and later, remove it if using GCC10 or earlier. */
  {
    __exidx_start = .;
    *(.ARM.exidx*)
    __exidx_end = .;
  } >FLASH

  .preinit_array (READONLY) : /* The READONLY keyword is only supported in GCC11 and later, remove it if using GCC10 or earlier. */
  {
    PROVIDE_HIDDEN (__preinit_array_start = .);
    KEEP (*(.preinit_array*))
    PROVIDE_HIDDEN (__preinit_array_end = .);
  } >FLASH

  .init_array (READONLY) : /* The READONLY keyword is only supported in GCC11 and later, remove it if using GCC10 or earlier. */
  {
    PROVIDE_HIDDEN (__init_array_start = .);
    KEEP (*(SORT(.init_array.*)))
    KEEP (*(.init_array*))
    PROVIDE_HIDDEN (__init_array_end = .);
  } >FLASH

  .fini_array (READONLY) : /* The READONLY keyword is only supported in GCC11 and later, remove it if using GCC10 or earlier. */
  {
    PROVIDE_HIDDEN (__fini_array_start = .);
    KEEP (*(SORT(.fini_array.*)))
    KEEP (*(.fini_array*))
    PROVIDE_HIDDEN (__fini_array_end = .);
  } >FLASH

  /* used by the startup to initialize data */
  _sidata = LOADADDR(.data);

  /* Initialized data sections goes into RAM, load LMA copy after code */
  .data :
  {
    . = ALIGN(4);
    _sdata = .;        /* create a global symbol at data start */
    *(.data)           /* .data sections */
    *(.data*)          /* .data* sections */
    *(.RamFunc)        /* .RamFunc sections */
    *(.RamFunc*)       /* .RamFunc* sections */

    . = ALIGN(4);
    _edata = .;        /* define a global symbol at data end */
  } >RAM_D1 AT> FLASH

  /* Uninitialized data section */
  . = ALIGN(4);
  .bss :
  {
    /* This is used by the startup in order to initialize the .bss section */
    _sbss = .;         /* define a global symbol at bss start */
    __bss_start__ = _sbss;
    *(.bss)
    *(.bss*)
    *(COMMON)

    . = ALIGN(4);
    _ebss = .;         /* define a global symbol at bss end */
    __bss_end__ = _ebss;
  } >RAM_D1

  /* User_heap_stack section, used to check that there is enough RAM left */
  ._user_heap_stack :
  {
    . = ALIGN(8);
    PROVIDE ( end = . );
    PROVIDE ( _end = . );
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(8);
  } >RAM_D1

  /* ETH_CODE: add placement of DMA descriptors and RX buffers.
   *
   * Layout of RAM_D2 (288K). The order is deliberate:
   *
   *   0x30000000  lwIP heap       131048 + 24            = 131072 B -> 0x3001FFFF
   *   0x30020000  Rx descriptors  ETH_RX_DESC_CNT(32) * 24 =   768 B -> 0x300202FF
   *   0x30020300  Tx descriptors  ETH_TX_DESC_CNT(16) * 24 =   384 B -> 0x3002047F
   *   0x30020800  Rx pbuf pool    ETH_RX_BUFFER_CNT(48) * sizeof(RxBuff_t)(32+1536)
   *                                                      = 75264 B -> 0x30032DFF
   *   0x30032E00  free: 84K, contiguous
   *
   * The descriptors' MPU region (main.c MPU_Config, from the .ioc) is the 2K at
   * 0x30020000; the pool starts after it, in ordinary memory. Counts and sizes
   * are the smallest that keep TCP at line rate with every fixture session
   * running (2026-12-13 sweep, decision 254): 32 Rx descriptors hold ~4 ms of
   * full-size frames, the pool is those 32 plus TCP_OOSEQ_MAX_PBUFS (8) plus 8
   * in flight.
   *
   * The heap comes first because an MPU region must be aligned to its own size.
   * The 128K region that marks the heap non-cacheable can therefore only start
   * at 0x30000000 or 0x30020000 -- put the descriptors first and the heap is
   * forced up to 0x30020000, stranding the ~108K in between. Descriptors and
   * pool are fixed-size, so nothing here moves unless MEM_SIZE changes.
   *
   * The heap occupies MEM_SIZE_ALIGNED + 2 * SIZEOF_STRUCT_MEM, not MEM_SIZE:
   * lwIP adds two 12-byte sentinel headers (mem_size_t becomes u32_t once
   * MEM_SIZE exceeds 64000). MEM_SIZE 131048 is picked so that 131048 + 24 is
   * exactly 128K -- raising it without growing the MPU region would push the
   * heap into the descriptors.
   *
   * These three addresses are the single source of truth for where the data
   * really lives; the ETH_*Address values in the .ioc only feed CubeMX's MPU
   * region generation. Keep both in step -- and note that an overlap here is
   * silent, because the lwIP heap is a raw pointer, not a linker section, so ld
   * cannot catch it. The ASSERTs below catch the descriptors and the pool
   * outgrowing their slots.
   */
  .lwip_sec (NOLOAD) :
  {
    . = ABSOLUTE(0x30020000);
    *(.RxDecripSection)
    ASSERT(. <= 0x30020300, "Ethernet Rx descriptors run into the Tx descriptors");

    . = ABSOLUTE(0x30020300);
    *(.TxDecripSection)
    ASSERT(. <= 0x30020800, "Ethernet Tx descriptors run out of their 2K MPU region");

    . = ABSOLUTE(0x30020800);
    *(.Rx_PoolSection)
    ASSERT(. <= 0x30048000, "Ethernet Rx pool runs past the end of RAM_D2");
  } >RAM_D2


  /* Remove information from the standard libraries */
  /DISCARD/ :
  {
    libc.a ( * )
    libm.a ( * )
    libgcc.a ( * )
  }

  .ARM.attributes 0 : { *(.ARM.attributes) }
}


