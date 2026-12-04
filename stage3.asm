%include "common.inc"

bits 64
org STAGE3_PHYS

hdr:
    dd S3_MAGIC
    dd img_end - hdr
    dq 0
    dq main
    dq 0

main:
    cli
    cld
    mov rsp, STACK_TOP
    cmp dword [BOOT_INFO], BOOT_MAGIC
    jne .bad

    call gi
    call ii
    call cin

    mov byte [cc], 0x0F
    lea rsi, [m_ban]
    call ps

    mov byte [cc], 0x0A
    lea rsi, [m_gdt]
    call ps
    lea rsi, [m_idt]
    call ps

    mov byte [cc], 0x0B
    call fbi

    mov byte [cc], 0x07
    call mmp

    mov byte [cc], 0x0A
    lea rsi, [m_ok]
    call ps

    mov ebx, COLOR_OK
    mov eax, 5
    call dbk
    jmp hang
.bad:
    mov word [TEXT_DBG + 10], 0x0CDB

hang:
    cli
    hlt
    jmp hang

gi:
    lgdt [gdtr]
    push 0x08
    lea rax, [.n]
    push rax
    o64 retf
.n:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor eax, eax
    mov fs, ax
    mov gs, ax
    ret

ii:
    lea rdi, [idt]
    lea rsi, [exl]
    mov ecx, 32
.l:
    mov rax, [rsi]
    mov [rdi], ax
    mov word [rdi + 2], 0x08
    mov word [rdi + 4], 0x8E00
    shr rax, 16
    mov [rdi + 6], ax
    shr rax, 16
    mov [rdi + 8], eax
    mov dword [rdi + 12], 0
    add rdi, 16
    add rsi, 8
    dec ecx
    jnz .l
    lidt [idtr]
    ret

exc:
    mov byte [cc], 0x0C
    lea rsi, [m_ex]
    call ps
    pop rax
    mov ecx, 2
    call phx
    lea rsi, [m_er]
    call ps
    pop rax
    mov ecx, 16
    call phx
    lea rsi, [m_ip]
    call ps
    pop rax
    mov ecx, 16
    call phx
    mov al, 10
    call pc
    jmp hang

cin:
    mov eax, [FB_ADDR]
    test eax, eax
    jz .t
    mov [fba], eax
    mov eax, [FB_PITCH]
    mov [fbp], eax
    mov eax, [FB_WIDTH]
    shr eax, 3
    mov [cols], eax
    mov eax, [FB_HEIGHT]
    shr eax, 4
    mov [rows], eax
    mov dword [top], 2
    jmp .c
.t:
    mov dword [fba], 0
    mov dword [cols], 80
    mov dword [rows], 24
    mov dword [top], 0
.c:
    call cls
    ret

cls:
    push rax
    push rcx
    push rdx
    push rdi
    mov eax, [top]
    mov [row], eax
    mov dword [col], 0
    mov edi, [fba]
    test edi, edi
    jz .t
    mov eax, [FB_HEIGHT]
    mul dword [fbp]
    mov ecx, eax
    shr ecx, 2
    xor eax, eax
    rep stosd
    jmp .b
.t:
    mov edi, 0xB8000
    mov ecx, 2000
    mov ax, 0x0720
    rep stosw
.b:
    call bks
    pop rdi
    pop rdx
    pop rcx
    pop rax
    ret

bks:
    push rax
    push rbx
    mov ebx, COLOR_OK
    xor eax, eax
.l:
    call dbk
    inc eax
    cmp eax, 5
    jb .l
    pop rbx
    pop rax
    ret

dbk:
    push rax
    push rcx
    push rdx
    push rdi
    mov edx, eax
    mov edi, [fba]
    test edi, edi
    jz .t
    lea ecx, [rdx + rdx * 2]
    lea ecx, [rcx * 8 + 8]
    shl ecx, 2
    add rdi, rcx
    mov ecx, [fbp]
    shl ecx, 3
    add rdi, rcx
    mov eax, ebx
    mov edx, 16
.r:
    push rdi
    mov ecx, 16
    rep stosd
    pop rdi
    mov ecx, [fbp]
    add rdi, rcx
    dec edx
    jnz .r
    jmp .x
.t:
    mov ax, 0x0ADB
    cmp ebx, COLOR_ERR
    jne .p
    mov ax, 0x0CDB
.p:
    mov [TEXT_DBG + rdx * 2], ax
.x:
    pop rdi
    pop rdx
    pop rcx
    pop rax
    ret

nl:
    mov dword [col], 0
    mov eax, [row]
    inc eax
    cmp eax, [rows]
    jb .s
    call cls
    ret
.s:
    mov [row], eax
    ret

pc:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11
    push r12
    cmp al, 10
    je .nl
    cmp al, 'a'
    jb .u
    cmp al, 'z'
    ja .u
    sub al, 32
.u:
    cmp al, 32
    jb .q
    cmp al, 95
    jbe .o
.q:
    mov al, '?'
.o:
    movzx ebx, al
    mov eax, [col]
    cmp eax, [cols]
    jb .p
    call nl
.p:
    cmp dword [fba], 0
    je .tx
    lea eax, [rbx - 32]
    lea rsi, [fnt + rax * 8]
    mov eax, [row]
    shl eax, 4
    mul dword [fbp]
    mov edi, eax
    mov eax, [col]
    shl eax, 5
    add edi, eax
    add edi, [fba]
    movzx eax, byte [cc]
    mov r8d, [pal + rax * 4]
    mov ecx, 8
.r:
    movzx r10d, byte [rsi]
    inc rsi
    mov r12d, 2
.d:
    mov r9, rdi
    mov r11d, r10d
    mov edx, 8
.b:
    xor eax, eax
    test r11d, 1
    jz .z
    mov eax, r8d
.z:
    mov [r9], eax
    add r9, 4
    shr r11d, 1
    dec edx
    jnz .b
    mov eax, [fbp]
    add rdi, rax
    dec r12d
    jnz .d
    dec ecx
    jnz .r
    jmp .i
.tx:
    mov eax, [row]
    imul eax, [cols]
    add eax, [col]
    lea edi, [rax * 2 + 0xB8000]
    mov al, bl
    mov ah, [cc]
    mov [rdi], ax
.i:
    inc dword [col]
    jmp .x
.nl:
    call nl
.x:
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    ret

ps:
    push rax
    push rsi
.l:
    lodsb
    test al, al
    jz .e
    call pc
    jmp .l
.e:
    pop rsi
    pop rax
    ret

phx:
    push rax
    push rcx
    push rdx
    mov rdx, rax
    mov r8d, ecx
    shl r8d, 2
.l:
    sub r8d, 4
    mov rax, rdx
    mov ecx, r8d
    shr rax, cl
    and eax, 15
    mov al, [hx + rax]
    call pc
    test r8d, r8d
    jnz .l
    pop rdx
    pop rcx
    pop rax
    ret

pd:
    push rax
    push rbx
    push rcx
    push rdx
    mov ebx, 10
    xor ecx, ecx
.d:
    xor edx, edx
    div ebx
    push rdx
    inc ecx
    test eax, eax
    jnz .d
.p:
    pop rax
    add al, '0'
    call pc
    dec ecx
    jnz .p
    pop rdx
    pop rcx
    pop rbx
    pop rax
    ret

fbi:
    cmp dword [fba], 0
    jne .f
    lea rsi, [m_nf]
    call ps
    ret
.f:
    lea rsi, [m_fb]
    call ps
    mov eax, [FB_ADDR]
    mov ecx, 8
    call phx
    mov al, ' '
    call pc
    mov eax, [FB_WIDTH]
    call pd
    mov al, 'X'
    call pc
    mov eax, [FB_HEIGHT]
    call pd
    mov al, 'X'
    call pc
    mov eax, [FB_BPP]
    call pd
    lea rsi, [m_pt]
    call ps
    mov eax, [FB_PITCH]
    call pd
    mov al, 10
    call pc
    ret

mmp:
    lea rsi, [m_mm]
    call ps
    mov r13d, [E820_COUNT]
    mov r14d, E820_BUF
    xor r15d, r15d
.l:
    test r13d, r13d
    jz .d
    mov rax, [r14]
    mov ecx, 16
    call phx
    mov al, ' '
    call pc
    mov rax, [r14 + 8]
    mov ecx, 16
    call phx
    mov al, ' '
    call pc
    mov eax, [r14 + 16]
    cmp eax, 1
    jne .n
    mov rdx, [r14 + 8]
    add r15, rdx
.n:
    lea ecx, [rax - 1]
    cmp ecx, 5
    jb .k
    mov ecx, 5
.k:
    lea eax, [rcx + rcx * 8]
    lea rsi, [tn + rax]
    call ps
    mov al, 10
    call pc
    add r14d, 24
    dec r13d
    jmp .l
.d:
    lea rsi, [m_us]
    call ps
    shr r15, 20
    mov eax, r15d
    call pd
    lea rsi, [m_mb]
    call ps
    ret

%assign i 0
%rep 32
ex %+ i:
%if i == 8 || (i >= 10 && i <= 14) || i == 17 || i == 21 || i == 29 || i == 30
%else
    push qword 0
%endif
    push qword i
    jmp exc
%assign i i+1
%endrep

align 16
exl:
%assign i 0
%rep 32
    dq ex %+ i
%assign i i+1
%endrep

align 16
gdt:
    dq 0
    dw 0x0000, 0x0000
    db 0x00, 0x9A, 0x20, 0x00
    dw 0xFFFF, 0x0000
    db 0x00, 0x92, 0xCF, 0x00
gdt_end:

gdtr:
    dw gdt_end - gdt - 1
    dq gdt

idtr:
    dw 32 * 16 - 1
    dq idt

align 16
idt:
    times 512 db 0

col:    dd 0
row:    dd 0
cols:   dd 80
rows:   dd 24
top:    dd 0
fba:    dd 0
fbp:    dd 0
cc:     db 0x07

align 4
pal:
    dd 0x00000000, 0x000000AA, 0x0000AA00, 0x0000AAAA
    dd 0x00AA0000, 0x00AA00AA, 0x00AA5500, 0x00AAAAAA
    dd 0x00555555, 0x005555FF, 0x0055FF55, 0x0055FFFF
    dd 0x00FF5555, 0x00FF55FF, 0x00FFFF55, 0x00FFFFFF

hx: db "0123456789ABCDEF"

tn:
    db "USABLE  ", 0
    db "RESERVED", 0
    db "ACPI RCL", 0
    db "ACPI NVS", 0
    db "BAD     ", 0
    db "UNKNOWN ", 0

m_ban:  db "PO STAGE3 KERNEL, LONG MODE", 10, 0
m_gdt:  db "GDT LOADED", 10, 0
m_idt:  db "IDT LOADED, 32 EXCEPTIONS", 10, 0
m_nf:   db "FB: NONE, TEXT MODE 80X24", 10, 0
m_fb:   db "FB: ADDR 0X", 0
m_pt:   db " PITCH ", 0
m_mm:   db "E820 BASE LEN TYPE", 10, 0
m_us:   db "USABLE MEM: ", 0
m_mb:   db " MB", 10, 0
m_ok:   db "STAGE3 OK", 10, 0
m_ex:   db "EXC VEC 0X", 0
m_er:   db " ERR 0X", 0
m_ip:   db " RIP 0X", 0

fnt:
    db 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    db 0x18, 0x3C, 0x3C, 0x18, 0x18, 0x00, 0x18, 0x00
    db 0x36, 0x36, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    db 0x36, 0x36, 0x7F, 0x36, 0x7F, 0x36, 0x36, 0x00
    db 0x0C, 0x3E, 0x03, 0x1E, 0x30, 0x1F, 0x0C, 0x00
    db 0x00, 0x63, 0x33, 0x18, 0x0C, 0x66, 0x63, 0x00
    db 0x1C, 0x36, 0x1C, 0x6E, 0x3B, 0x33, 0x6E, 0x00
    db 0x06, 0x06, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00
    db 0x18, 0x0C, 0x06, 0x06, 0x06, 0x0C, 0x18, 0x00
    db 0x06, 0x0C, 0x18, 0x18, 0x18, 0x0C, 0x06, 0x00
    db 0x00, 0x66, 0x3C, 0xFF, 0x3C, 0x66, 0x00, 0x00
    db 0x00, 0x0C, 0x0C, 0x3F, 0x0C, 0x0C, 0x00, 0x00
    db 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C, 0x06
    db 0x00, 0x00, 0x00, 0x3F, 0x00, 0x00, 0x00, 0x00
    db 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C, 0x00
    db 0x60, 0x30, 0x18, 0x0C, 0x06, 0x03, 0x01, 0x00
    db 0x3E, 0x63, 0x73, 0x7B, 0x6F, 0x67, 0x3E, 0x00
    db 0x0C, 0x0E, 0x0C, 0x0C, 0x0C, 0x0C, 0x3F, 0x00
    db 0x1E, 0x33, 0x30, 0x1C, 0x06, 0x33, 0x3F, 0x00
    db 0x1E, 0x33, 0x30, 0x1C, 0x30, 0x33, 0x1E, 0x00
    db 0x38, 0x3C, 0x36, 0x33, 0x7F, 0x30, 0x78, 0x00
    db 0x3F, 0x03, 0x1F, 0x30, 0x30, 0x33, 0x1E, 0x00
    db 0x1C, 0x06, 0x03, 0x1F, 0x33, 0x33, 0x1E, 0x00
    db 0x3F, 0x33, 0x30, 0x18, 0x0C, 0x0C, 0x0C, 0x00
    db 0x1E, 0x33, 0x33, 0x1E, 0x33, 0x33, 0x1E, 0x00
    db 0x1E, 0x33, 0x33, 0x3E, 0x30, 0x18, 0x0E, 0x00
    db 0x00, 0x0C, 0x0C, 0x00, 0x00, 0x0C, 0x0C, 0x00
    db 0x00, 0x0C, 0x0C, 0x00, 0x00, 0x0C, 0x0C, 0x06
    db 0x18, 0x0C, 0x06, 0x03, 0x06, 0x0C, 0x18, 0x00
    db 0x00, 0x00, 0x3F, 0x00, 0x00, 0x3F, 0x00, 0x00
    db 0x06, 0x0C, 0x18, 0x30, 0x18, 0x0C, 0x06, 0x00
    db 0x1E, 0x33, 0x30, 0x18, 0x0C, 0x00, 0x0C, 0x00
    db 0x3E, 0x63, 0x7B, 0x7B, 0x7B, 0x03, 0x1E, 0x00
    db 0x0C, 0x1E, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x00
    db 0x3F, 0x66, 0x66, 0x3E, 0x66, 0x66, 0x3F, 0x00
    db 0x3C, 0x66, 0x03, 0x03, 0x03, 0x66, 0x3C, 0x00
    db 0x1F, 0x36, 0x66, 0x66, 0x66, 0x36, 0x1F, 0x00
    db 0x7F, 0x46, 0x16, 0x1E, 0x16, 0x46, 0x7F, 0x00
    db 0x7F, 0x46, 0x16, 0x1E, 0x16, 0x06, 0x0F, 0x00
    db 0x3C, 0x66, 0x03, 0x03, 0x73, 0x66, 0x7C, 0x00
    db 0x33, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x33, 0x00
    db 0x1E, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00
    db 0x78, 0x30, 0x30, 0x30, 0x33, 0x33, 0x1E, 0x00
    db 0x67, 0x66, 0x36, 0x1E, 0x36, 0x66, 0x67, 0x00
    db 0x0F, 0x06, 0x06, 0x06, 0x46, 0x66, 0x7F, 0x00
    db 0x63, 0x77, 0x7F, 0x7F, 0x6B, 0x63, 0x63, 0x00
    db 0x63, 0x67, 0x6F, 0x7B, 0x73, 0x63, 0x63, 0x00
    db 0x1C, 0x36, 0x63, 0x63, 0x63, 0x36, 0x1C, 0x00
    db 0x3F, 0x66, 0x66, 0x3E, 0x06, 0x06, 0x0F, 0x00
    db 0x1E, 0x33, 0x33, 0x33, 0x3B, 0x1E, 0x38, 0x00
    db 0x3F, 0x66, 0x66, 0x3E, 0x36, 0x66, 0x67, 0x00
    db 0x1E, 0x33, 0x07, 0x0E, 0x38, 0x33, 0x1E, 0x00
    db 0x3F, 0x2D, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00
    db 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x3F, 0x00
    db 0x33, 0x33, 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x00
    db 0x63, 0x63, 0x63, 0x6B, 0x7F, 0x77, 0x63, 0x00
    db 0x63, 0x63, 0x36, 0x1C, 0x1C, 0x36, 0x63, 0x00
    db 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x0C, 0x1E, 0x00
    db 0x7F, 0x63, 0x31, 0x18, 0x4C, 0x66, 0x7F, 0x00
    db 0x1E, 0x06, 0x06, 0x06, 0x06, 0x06, 0x1E, 0x00
    db 0x03, 0x06, 0x0C, 0x18, 0x30, 0x60, 0x40, 0x00
    db 0x1E, 0x18, 0x18, 0x18, 0x18, 0x18, 0x1E, 0x00
    db 0x08, 0x1C, 0x36, 0x63, 0x00, 0x00, 0x00, 0x00
    db 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF

align 512, db 0
img_end:
