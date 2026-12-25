/*
 * SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The engine plugin: one image, linked to run at the address of the app's
 * plugin area (rct_plugin_area in port/app/rct_plugin.c). The link
 * (link_plugin.py) gives that address as __plugin_area and its end as
 * __plugin_area_end, and the app's own symbols with --just-symbols: a call
 * from the engine into the C library or the port goes straight to the app's
 * code. Code, data and .bss are one block, in the order the head describes.
 * From tanmatsu-scummvm's plugin.ld.
 */

EXTERN(rct_plugin_head)

SECTIONS
{
    . = __plugin_area;

    .text : {
        KEEP(*(.rct_plugin_head))
        *(.text.unlikely .text.unlikely.*)
        *(.text .text.* .gnu.linkonce.t.*)
        *(.iram1 .iram1.*)
    }

    .rodata : ALIGN(16) {
        *(.rodata .rodata.* .gnu.linkonce.r.*)
        *(.srodata .srodata.*)
        *(.flash.rodata .flash.rodata.*)
    }

    /* The engine throws: its unwind tables stay, closed by a zero word, and
       the app registers them (port/app/rct_plugin.c). */
    .eh_frame : ALIGN(4) {
        __plugin_eh_frame = .;
        KEEP(*(.eh_frame))
        LONG(0)
    }

    .gcc_except_table : ALIGN(4) {
        *(.gcc_except_table .gcc_except_table.*)
    }

    .init_array : ALIGN(4) {
        __plugin_ctors = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
        KEEP(*(.init_array .ctors))
        __plugin_ctors_end = .;
    }

    .fini_array : ALIGN(4) {
        __plugin_dtors = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.fini_array.*) SORT_BY_INIT_PRIORITY(.dtors.*)))
        KEEP(*(.fini_array .dtors))
        __plugin_dtors_end = .;
    }

    .data : ALIGN(16) {
        *(.data .data.* .gnu.linkonce.d.*)
        *(.sdata .sdata.* .sdata2 .sdata2.* .gnu.linkonce.s.*)
        *(.dram1 .dram1.*)
        . = ALIGN(16);
        __plugin_file_end = .;
    }

    .bss (NOLOAD) : ALIGN(16) {
        *(.sbss .sbss.* .gnu.linkonce.sb.*)
        *(.bss .bss.* .gnu.linkonce.b.*)
        *(.ext_ram.bss .ext_ram.bss.*)
        *(COMMON)
        . = ALIGN(16);
    }
    __plugin_end = .;

    ASSERT(__plugin_end <= __plugin_area_end, "The plugin does not fit in the plugin area: make RCT_PLUGIN_AREA_KB bigger")

    /DISCARD/ : {
        *(.eh_frame_hdr)
        *(.comment .note .note.*)
    }
}
