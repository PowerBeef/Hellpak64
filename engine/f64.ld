/* ========================================================================
 *
 * n64.ld -- Libdragon linker script
 *
 * Originally based on n64ld.x, developed by Frank Somers <frank@g0dev.com>,
 * with modifications by hcs (halleyscometsoftware@hotmail.com),
 * released under the Unlicense.
 * ========================================================================
 */

OUTPUT_FORMAT ("elf32-bigmips", "elf32-bigmips", "elf32-littlemips")
OUTPUT_ARCH (mips)
EXTERN (_start)
ENTRY (_start)

PHDRS
{
    irq PT_LOAD AT ( 0x80000000 );
    main PT_LOAD AT ( 0x80000400 );
}

SECTIONS {
    .intvectors 0x80000000 : {
        . = ALIGN(32);
        KEEP(*(.intvectors))
        __intvectors_end = .;
    } :irq

    /* The text section carries the app code and its relocation addr is
    * the first byte of the cart domain in cached, unmapped memory
    */
    .text 0x80000400 : {
        __text_start = .;
        *(.boot)
        . = ALIGN(16);
        /* The hot code of the game and of the SDK, each function at its own
           position within the 16 KiB instruction cache. */
        INCLUDE layout/code.ld
        . += DEFINED(fd_shift_text) ? fd_shift_text : 0;
        *(.text)
        *(.text.*)
        *(fdtest_text)
        KEEP(*(keep.text.*))
        *(.init)
        *(.fini)
        *(.gnu.linkonce.t.*)
        . = ALIGN(16);
        __text_end  = .;
    } :main

   .eh_frame_hdr : { *(.eh_frame_hdr) }
   .eh_frame : { 
        __EH_FRAME_BEGIN__ = .; /* Define symbol for accessing eh_frame section */
        KEEP (*(.eh_frame)) 
    }
   .gcc_except_table : { *(.gcc_except_table*) } 
   .jcr : { KEEP (*(.jcr)) } 

    /* Positions inside a section count from its start. */
    . = ALIGN(8192);
    .rodata : {
        INCLUDE layout/rodata.ld
        *(.rdata)
        *(.rodata)
        *(.rodata.*)
        *(fdtest_rodata)
        KEEP(*(keep.rodata.*))
        *(.gnu.linkonce.r.*)
        . = ALIGN(4);
        __tdata_align = .;
        LONG (ALIGNOF(.tdata));
        . = ALIGN(8);
    }

    /* This is important to keep __CTOR_END__ consistent */
    . = ALIGN(4);

    .ctors : {
        __CTOR_LIST__ = .;
        /* Actually we should place the count here like;

        LONG((__CTOR_END__ - __CTOR_LIST__) / 4 - 2)

        but g++ seem to already do this (though incorrectly placing an 0xFFFFFFFF)
        and that breaks things if we also add it. Ideally this should be parsed
        by the code but we already know the end as well.

        The new build system links everything via g++ by default and should use
        __wrap___do_global_ctors and enables it via the --wrap linker option.
        When linking with ld, we should use __do_global_ctors, which is the default
        if you don't provide the --wrap option. */
        KEEP(*(EXCLUDE_FILE (*crtend.o) .ctors))
        KEEP(*(SORT(.ctors.*)))
        KEEP(*crtend.o(.ctors))
         /* Similarly we should have a;

        LONG(0)

        here, and g++ seem to insert it at __CTOR_END__ */
        __CTOR_END__ = .;
    }

    . = ALIGN(8);

    /* Data section has relocation address at start of RAM in cached,
    * unmapped memory, but is loaded just at the end of the text segment,
    * and must be copied to the correct location at startup
    * Gather all initialised data together.  The memory layout
    * will place the global initialised data at the lowest addrs.
    * The lit8, lit4, sdata and sbss sections have to be placed
    * together in that order from low to high addrs with the _gp symbol
    * positioned (aligned) at the start of the sdata section.
    * We then finish off with the standard bss section
    */
    /* The data cache has 8 KiB and is direct mapped as well. The files in
       layout/ hold the position of every busy variable. */
    . = ALIGN(8192);
    .data : {
        __data_start = .;
        . = ALIGN(16); fd_data_start = .;
        INCLUDE layout/ddata.ld
        *vendor/doom/linuxdoom-1.10/*.o(.data .data.* .sdata .sdata.*)
        . = ALIGN(16); fd_data_end = .;
        INCLUDE layout/data.ld
        *(.data)
        *(.data.*)
        KEEP(*(keep.data.*))
        *(.gnu.linkonce.d.*)
        . = ALIGN(8);
    }
    
    .tdata : {
        __tls_base = .;
        __tdata_start = .;
        *(.tdata)
        *(.tdata.*)
        *(.gnu.linkonce.td.*)
        __tdata_end = .;
    }
    
    .tbss : {
        __tbss_start = .;
        *(.tbss)
        *(.tbss.*)
        *(.gnu.linkonce.tb.*)
        . = ALIGN(8);
        __tbss_end = .;
        __tls_end = .;
    }
    
    /* Fix dot for TBSS Sections */
    . = .+(__tbss_end-__tbss_start);
    
    /* Small data START */
    . = ALIGN(16);
    INCLUDE layout/small.ld
    .sdata : {
        _gp = . + 0x8000;
        *(.sdata)
        *(.sdata.*)
        *(.gnu.linkonce.s.*)
        . = ALIGN(8);
    }

    .lit8 : {
        *(.lit8)
        . = ALIGN(8);
    }
    .lit4 : {
        *(.lit4)
        . = ALIGN(8);
    }

    . = ALIGN(8);
    __data_end = .;

    /* Here the ROM is finished. The rest is just in RAM */
    . = ALIGN(8);
    __rom_end = .;

    .sbss : {
        __bss_start = .;
        . = ALIGN(8); fd_small_start = .;
        *vendor/doom/linuxdoom-1.10/*.o(.sbss .sbss.* .scommon .scommon.*)
        . = ALIGN(8); fd_small_end = .;
        *(.sbss)
        *(.sbss.*)
        *(.gnu.linkonce.sb.*)
        *(.scommon)
        *(.scommon.*)
    }

    /* Small data END */

    . = ALIGN(8);
    . = ALIGN(8192);
    .bss : {
        . = ALIGN(16); fd_zero_start = .;
        INCLUDE layout/dbss.ld
        *(.bss.fd_views)
        *vendor/doom/linuxdoom-1.10/*.o(.bss .bss.* .sbss .sbss.* COMMON)
        . = ALIGN(16); fd_zero_end = .;
        INCLUDE layout/bss.ld
        . += DEFINED(fd_shift_data) ? fd_shift_data : 0;
        *(.bss)
        *(.bss*)
        *(.gnu.linkonce.b.*)
        *(COMMON)
        *(fd_late_bss)
        *(fd_stream_bss)
        . = ALIGN(8);
        __th_tdata_copy = .;
        . = .+(__tdata_end-__tdata_start);
        . = ALIGN(8);
        /* Keep the initial heap offset stable as device BSS grows. */
        . = ALIGN(. + 0x680, 8192) - 0x680;
        __bss_end = .;
    }

    . = ALIGN(8);

    /* Deprecated */
    end = .;
}

/* Give an assert for a too huge binary. The maximum allowed size here is 8 MiB,
   minus the space for the stack and the initial low memory section. 
   Notice the exact size doesn't matter much: we want to detect mistakes that
   would be much harder to find at runtime when no heap is available... */
ASSERT(end - __text_start <= 8*1024*1024 - 64*1024 - 1024, "ERROR: the generated ELF is too big for N64 memory")
