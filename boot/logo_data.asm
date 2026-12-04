bits 64

section .rodata.logo progbits alloc noexec nowrite align=16
global stage3_logo_start
global stage3_logo_end

stage3_logo_start:
    incbin "out/point_logo.rgb565"
stage3_logo_end:

section .note.GNU-stack noalloc noexec nowrite progbits
