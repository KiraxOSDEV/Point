BOOT_INFO       equ 0x0500
BOOT_DRIVE      equ 0x0504
FB_ADDR         equ 0x0508
FB_PITCH        equ 0x050C
FB_WIDTH        equ 0x0510
FB_HEIGHT       equ 0x0514
FB_BPP          equ 0x0518
E820_COUNT      equ 0x051C
CURSOR          equ 0x0520

E820_BUF        equ 0x1000
VBE_INFO        equ 0x0600
MODE_INFO       equ 0x0800

STAGE1_ADDR     equ 0x7C00
STAGE2_ADDR     equ 0x7E00
STAGE2_SECTORS  equ 16

STAGE3_LBA      equ 17
STAGE3_SEG      equ 0x1000
STAGE3_PHYS     equ 0x10000
STAGE3_MAX      equ 0x60000

PML4_ADDR       equ 0x70000
PDPT_ADDR       equ 0x71000
PD_ADDR         equ 0x72000
STACK_TOP       equ 0x80000

TEXT_DBG        equ 0xB8F00

BOOT_MAGIC      equ 0x4E494F50
S3_MAGIC        equ 0x33544E50

COLOR_OK        equ 0x0000FF00
COLOR_ERR       equ 0x00FF0000
