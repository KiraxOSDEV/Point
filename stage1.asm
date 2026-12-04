%include "common.inc"

bits 16
org STAGE1_ADDR

    jmp 0x0000:start

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, STAGE1_ADDR
    sti
    cld

    mov [BOOT_DRIVE], dl
    mov dword [BOOT_INFO], BOOT_MAGIC
    mov word [CURSOR], 0

    mov ax, 0x0003
    int 0x10

    mov si, msg_start
    mov cl, 0x0F
    call puts

    mov ah, 0x41
    mov bx, 0x55AA
    mov dl, [BOOT_DRIVE]
    int 0x13
    jc fail_ext
    cmp bx, 0xAA55
    jne fail_ext

    mov si, msg_ext
    mov cl, 0x0A
    call puts

    mov si, dap
    mov dl, [BOOT_DRIVE]
    mov ah, 0x42
    int 0x13
    jc fail_disk

    mov si, msg_loaded
    mov cl, 0x0A
    call puts

    mov dl, [BOOT_DRIVE]
    jmp 0x0000:STAGE2_ADDR

fail_ext:
    mov si, msg_fail_ext
    jmp fail

fail_disk:
    mov si, msg_fail_disk

fail:
    mov cl, 0x0C
    call puts
.halt:
    cli
    hlt
    jmp .halt

puts:
    push es
    mov ax, 0xB800
    mov es, ax
    mov di, [CURSOR]
    mov ah, cl
.next:
    lodsb
    test al, al
    jz .end
    stosw
    jmp .next
.end:
    mov ax, di
    xor dx, dx
    mov bx, 160
    div bx
    inc ax
    mul bx
    mov [CURSOR], ax
    pop es
    ret

dap:
    db 0x10
    db 0
    dw STAGE2_SECTORS
    dw STAGE2_ADDR
    dw 0
    dq 1

msg_start:      db "[S1] Point OS stage1 started", 0
msg_ext:        db "[S1] INT 13h extensions OK", 0
msg_loaded:     db "[S1] stage2 loaded, jumping", 0
msg_fail_ext:   db "[S1] FAIL: no INT 13h extensions", 0
msg_fail_disk:  db "[S1] FAIL: cannot read stage2", 0

times 510 - ($ - $$) db 0
dw 0xAA55
