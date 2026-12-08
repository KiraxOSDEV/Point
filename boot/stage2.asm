%include "common.inc"

%macro PRINT 2
    mov si, %1
    mov cl, %2
    call puts
%endmacro

bits 16
org STAGE2_ADDR

stage2_start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, STAGE1_ADDR
    sti
    cld

    PRINT msg_start, 0x0F

    call check_cpu
    PRINT msg_cpu, 0x0A

    call enable_a20
    PRINT msg_a20, 0x0A

    call detect_memory
    PRINT msg_mem, 0x0A

    call load_stage3
    PRINT msg_s3, 0x0A

    call setup_vbe
    jc .novbe
    PRINT msg_vbe, 0x0A
    jmp .go
.novbe:
    PRINT msg_novbe, 0x0E
.go:
    PRINT msg_pm, 0x0F

    call enter_graphics

    cli
    lgdt [gdt_desc]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:pm_entry

check_cpu:
    pushfd
    pop eax
    mov ecx, eax
    xor eax, 0x200000
    push eax
    popfd
    pushfd
    pop eax
    push ecx
    popfd
    xor eax, ecx
    jz fail_cpu
    mov eax, 0x80000000
    cpuid
    cmp eax, 0x80000001
    jb fail_cpu
    mov eax, 0x80000001
    cpuid
    test edx, 1 << 29
    jz fail_cpu
    ret

check_a20:
    push ds
    push es
    xor ax, ax
    mov ds, ax
    not ax
    mov es, ax
    mov si, 0x0600
    mov di, 0x0610
    mov al, [ds:si]
    push ax
    mov al, [es:di]
    push ax
    mov byte [ds:si], 0x00
    mov byte [es:di], 0xFF
    cmp byte [ds:si], 0xFF
    pop ax
    mov [es:di], al
    pop ax
    mov [ds:si], al
    pop es
    pop ds
    ret

enable_a20:
    call check_a20
    jne .ok
    mov ax, 0x2401
    int 0x15
    call check_a20
    jne .ok
    in al, 0x92
    or al, 2
    and al, 0xFE
    out 0x92, al
    call check_a20
    jne .ok
    mov si, msg_f_a20
    jmp fail
.ok:
    ret

detect_memory:
    xor ebx, ebx
    xor bp, bp
    mov di, E820_BUF
.next:
    mov dword [di + 20], 1
    mov eax, 0xE820
    mov edx, 0x534D4150
    mov ecx, 24
    int 0x15
    jc .done
    cmp eax, 0x534D4150
    jne .done
    jcxz .skip
    test byte [di + 20], 1
    jz .skip
    inc bp
    add di, 24
.skip:
    test ebx, ebx
    jz .done
    cmp bp, 128
    jb .next
.done:
    test bp, bp
    jz .fail
    movzx eax, bp
    mov [E820_COUNT], eax
    ret
.fail:
    mov si, msg_f_mem
    jmp fail

read_sectors:
    push cx
    push bp
    mov [dap_lba], eax
    mov [dap_cnt], cx
    mov [dap_seg], bx
    mov bp, 3
.try:
    mov si, dap
    mov dl, [BOOT_DRIVE]
    mov ah, 0x42
    int 0x13
    jnc .out
    xor ax, ax
    mov dl, [BOOT_DRIVE]
    int 0x13
    dec bp
    jnz .try
    stc
.out:
    pop bp
    pop cx
    ret

load_stage3:
    mov eax, STAGE3_LBA
    mov cx, 1
    mov bx, STAGE3_SEG
    call read_sectors
    jc fail_disk
    mov ax, STAGE3_SEG
    mov fs, ax
    cmp dword [fs:0], S3_MAGIC
    jne fail_magic
    mov eax, [fs:4]
    cmp eax, STAGE3_MAX
    ja fail_size
    cmp eax, 32
    jb fail_size
    add eax, 511
    shr eax, 9
    dec eax
    mov [remaining], ax
    mov dword [cur_lba], STAGE3_LBA + 1
    mov word [cur_seg], STAGE3_SEG + 0x20
.loop:
    mov cx, [remaining]
    test cx, cx
    jz .done
    cmp cx, 32
    jbe .go
    mov cx, 32
.go:
    mov eax, [cur_lba]
    mov bx, [cur_seg]
    call read_sectors
    jc fail_disk
    movzx eax, cx
    add [cur_lba], eax
    sub [remaining], cx
    shl cx, 5
    add [cur_seg], cx
    jmp .loop
.done:
    ret

setup_vbe:
    mov dword [FB_ADDR], 0
    mov word [best_mode], 0
    mov word [best_w], 0
    mov dword [VBE_INFO], 'VBE2'
    mov ax, 0x4F00
    mov di, VBE_INFO
    int 0x10
    cmp ax, 0x004F
    jne .none
    cmp dword [VBE_INFO], 'VESA'
    jne .none
    mov si, [VBE_INFO + 14]
    mov ax, [VBE_INFO + 16]
    mov fs, ax
.scan:
    mov cx, [fs:si]
    add si, 2
    cmp cx, 0xFFFF
    je .pick
    mov [cur_mode], cx
    push si
    push fs
    mov ax, 0x4F01
    mov di, MODE_INFO
    int 0x10
    cmp ax, 0x004F
    jne .skip
    mov ax, [MODE_INFO]
    and ax, 0x0091
    cmp ax, 0x0091
    jne .skip
    cmp byte [MODE_INFO + 25], 32
    jne .skip
    cmp byte [MODE_INFO + 27], 6
    jne .skip
    cmp byte [MODE_INFO + 32], 16
    jne .skip
    cmp byte [MODE_INFO + 36], 0
    jne .skip
    mov ax, [MODE_INFO + 18]
    cmp ax, 1024
    ja .skip
    cmp ax, [best_w]
    jbe .skip
    mov [best_w], ax
    mov ax, [cur_mode]
    mov [best_mode], ax
.skip:
    pop fs
    pop si
    jmp .scan
.pick:
    mov cx, [best_mode]
    test cx, cx
    jz .none
    mov ax, 0x4F01
    mov di, MODE_INFO
    int 0x10
    cmp ax, 0x004F
    jne .none
    mov eax, [MODE_INFO + 40]
    mov [FB_ADDR], eax
    movzx eax, word [MODE_INFO + 16]
    mov [FB_PITCH], eax
    movzx eax, word [MODE_INFO + 18]
    mov [FB_WIDTH], eax
    movzx eax, word [MODE_INFO + 20]
    mov [FB_HEIGHT], eax
    movzx eax, byte [MODE_INFO + 25]
    mov [FB_BPP], eax
    clc
    ret
.none:
    stc
    ret

enter_graphics:
    cmp dword [FB_ADDR], 0
    je .skip
    mov ax, 0x8600
    mov cx, 0x0016
    mov dx, 0xE360
    int 0x15
    mov ax, 0x4F02
    mov bx, [best_mode]
    or bx, 0x4000
    int 0x10
    cmp ax, 0x004F
    je .skip
    mov dword [FB_ADDR], 0
    mov ax, 0x0003
    int 0x10
.skip:
    ret

fail_cpu:
    mov si, msg_f_cpu
    jmp fail

fail_disk:
    mov si, msg_f_disk
    jmp fail

fail_magic:
    mov si, msg_f_magic
    jmp fail

fail_size:
    mov si, msg_f_size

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

bits 32

pm_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, STACK_TOP

    mov ebx, COLOR_OK
    xor eax, eax
    call dbg_block32

    mov edi, PML4_ADDR
    xor eax, eax
    mov ecx, 6144
    rep stosd

    mov dword [PML4_ADDR], PDPT_ADDR | 3
    mov dword [PDPT_ADDR], PD_ADDR | 3
    mov dword [PDPT_ADDR + 8], (PD_ADDR + 0x1000) | 3
    mov dword [PDPT_ADDR + 16], (PD_ADDR + 0x2000) | 3
    mov dword [PDPT_ADDR + 24], (PD_ADDR + 0x3000) | 3

    mov edi, PD_ADDR
    mov eax, 0x83
    mov ecx, 2048
.pd:
    mov [edi], eax
    mov dword [edi + 4], 0
    add eax, 0x200000
    add edi, 8
    loop .pd

    mov ebx, COLOR_OK
    mov eax, 1
    call dbg_block32

    mov eax, cr4
    or eax, 1 << 5
    mov cr4, eax
    mov eax, PML4_ADDR
    mov cr3, eax
    mov ecx, 0xC0000080
    rdmsr
    or eax, 1 << 8
    wrmsr
    mov eax, cr0
    or eax, 1 << 31
    mov cr0, eax

    mov ebx, COLOR_OK
    mov eax, 2
    call dbg_block32

    jmp 0x18:lm_entry

dbg_block32:
    pushad
    mov edx, eax
    mov edi, [FB_ADDR]
    test edi, edi
    jz .text
    lea ecx, [edx + edx * 2]
    lea ecx, [ecx * 8 + 8]
    shl ecx, 2
    add edi, ecx
    mov ecx, [FB_PITCH]
    shl ecx, 3
    add edi, ecx
    mov eax, ebx
    mov edx, 16
.row:
    push edi
    mov ecx, 16
    rep stosd
    pop edi
    add edi, [FB_PITCH]
    dec edx
    jnz .row
    jmp .done
.text:
    mov ax, 0x0ADB
    cmp ebx, COLOR_ERR
    jne .put
    mov ax, 0x0CDB
.put:
    mov [TEXT_DBG + edx * 2], ax
.done:
    popad
    ret

bits 64

lm_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor eax, eax
    mov fs, ax
    mov gs, ax
    mov rsp, STACK_TOP

    mov ebx, COLOR_OK
    mov eax, 3
    call dbg_block64

    cmp dword [STAGE3_PHYS], S3_MAGIC
    jne .bad
    mov rax, [STAGE3_PHYS + 16]
    test rax, rax
    jz .bad

    mov ebx, COLOR_OK
    mov r8, rax
    mov eax, 4
    call dbg_block64

    mov edi, BOOT_INFO
    call r8
.hang:
    cli
    hlt
    jmp .hang
.bad:
    mov ebx, COLOR_ERR
    mov eax, 4
    call dbg_block64
    jmp .hang

dbg_block64:
    push rax
    push rcx
    push rdx
    push rdi
    mov edx, eax
    mov edi, [FB_ADDR]
    test edi, edi
    jz .text
    lea ecx, [rdx + rdx * 2]
    lea ecx, [rcx * 8 + 8]
    shl ecx, 2
    add rdi, rcx
    mov ecx, [FB_PITCH]
    shl ecx, 3
    add rdi, rcx
    mov eax, ebx
    mov edx, 16
.row:
    push rdi
    mov ecx, 16
    rep stosd
    pop rdi
    mov ecx, [FB_PITCH]
    add rdi, rcx
    dec edx
    jnz .row
    jmp .done
.text:
    mov ax, 0x0ADB
    cmp ebx, COLOR_ERR
    jne .put
    mov ax, 0x0CDB
.put:
    mov [TEXT_DBG + rdx * 2], ax
.done:
    pop rdi
    pop rdx
    pop rcx
    pop rax
    ret

bits 16

align 8
gdt:
    dq 0
    dw 0xFFFF, 0x0000
    db 0x00, 0x9A, 0xCF, 0x00
    dw 0xFFFF, 0x0000
    db 0x00, 0x92, 0xCF, 0x00
    dw 0x0000, 0x0000
    db 0x00, 0x9A, 0x20, 0x00
gdt_end:

gdt_desc:
    dw gdt_end - gdt - 1
    dd gdt

dap:
    db 0x10
    db 0
dap_cnt:
    dw 0
dap_off:
    dw 0
dap_seg:
    dw 0
dap_lba:
    dq 0

remaining:  dw 0
cur_lba:    dd 0
cur_seg:    dw 0
cur_mode:   dw 0
best_mode:  dw 0
best_w:     dw 0

msg_start:      db "[S2] Stage2 started", 0
msg_cpu:        db "[S2] CPUID and long mode supported", 0
msg_a20:        db "[S2] A20 enabled", 0
msg_mem:        db "[S2] E820 memory map saved", 0
msg_s3:         db "[S2] Stage3 loaded to 0x10000, header OK", 0
msg_vbe:        db "[S2] VBE 32bpp linear framebuffer selected", 0
msg_novbe:      db "[S2] VBE unavailable, staying in text mode", 0
msg_pm:         db "[S2] Entering PM and LM, progress blocks 0-4 on bottom/top row", 0
msg_f_cpu:      db "[S2] FAIL: CPU has no long mode", 0
msg_f_a20:      db "[S2] FAIL: cannot enable A20", 0
msg_f_mem:      db "[S2] FAIL: E820 not supported", 0
msg_f_disk:     db "[S2] FAIL: disk read error", 0
msg_f_magic:    db "[S2] FAIL: stage3 magic mismatch", 0
msg_f_size:     db "[S2] FAIL: stage3 size invalid", 0

times (STAGE2_SECTORS * 512) - ($ - $$) db 0
