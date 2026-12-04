OUTPUT_FORMAT(elf64-x86-64)
ENTRY(stage3_entry)

SECTIONS
{
    . = 0x10000;
    __stage3_start = .;

    .header :
    {
        LONG(0x33544E50)
        LONG(__stage3_file_end - __stage3_start)
        QUAD(0)
        QUAD(stage3_entry)
        QUAD(0)
    }

    .text : ALIGN(16)
    {
        KEEP(*(.text.entry))
        *(.text .text.*)
    }

    .rodata : ALIGN(16)
    {
        *(.rodata .rodata.*)
    }

    .data : ALIGN(16)
    {
        *(.data .data.*)
    }

    __stage3_file_end = .;

    .bss (NOLOAD) : ALIGN(16)
    {
        __bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        __bss_end = .;
    }

    /DISCARD/ :
    {
        *(.comment)
        *(.eh_frame .eh_frame.*)
        *(.note .note.*)
    }
}
