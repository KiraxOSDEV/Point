#!/bin/sh
set -e
cd "$(dirname "$0")"

o=out
img=$o/po.img
mkdir -p "$o"

nasm -Iboot/ -f bin boot/stage1.asm -o "$o/s1.bin"
nasm -Iboot/ -f bin boot/stage2.asm -o "$o/s2.bin"
gcc -std=c11 -O2 -Wall -Wextra -Werror \
    tools/bmp_to_rgb565.c -o "$o/bmp_to_rgb565"
"$o/bmp_to_rgb565" assets/point.bmp "$o/point_logo.rgb565"
nasm -f elf64 boot/stage3_entry.asm -o "$o/stage3_entry.o"
nasm -f elf64 boot/logo_data.asm -o "$o/logo_data.o"

cflags="-m64 -std=gnu11 -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -mno-red-zone -mno-sse -mno-sse2 -mno-mmx -mcmodel=small -Wall -Wextra -Werror"
gcc $cflags -Iinclude -c boot/stage3.c -o "$o/stage3.o"
gcc $cflags -Iinclude -c drivers/graphics/vbe.c -o "$o/vbe.o"
gcc $cflags -Iinclude -c drivers/graphics/framebuffer.c -o "$o/framebuffer.o"
gcc $cflags -Iinclude -c drivers/graphics/text.c -o "$o/text.o"
gcc $cflags -Iinclude -c drivers/memory/pmm.c -o "$o/pmm.o"
gcc $cflags -Iinclude -c drivers/memory/slub.c -o "$o/slub.o"
gcc $cflags -Iinclude -c drivers/serial/serial.c -o "$o/serial.o"
gcc $cflags -Iinclude -c kernel/kprintf.c -o "$o/kprintf.o"
gcc $cflags -Iinclude -c kernel/gdt.c -o "$o/gdt.o"
gcc $cflags -Iinclude -c kernel/idt.c -o "$o/idt.o"

ld -m elf_x86_64 -nostdlib --build-id=none -T boot/stage3.ld \
    -o "$o/stage3.elf" "$o/stage3_entry.o" "$o/logo_data.o" "$o/stage3.o" \
    "$o/vbe.o" "$o/framebuffer.o" "$o/text.o" "$o/pmm.o" "$o/slub.o" \
    "$o/serial.o" "$o/kprintf.o" "$o/gdt.o" "$o/idt.o"
objcopy -O binary "$o/stage3.elf" "$o/s3.bin"

a=$(wc -c < $o/s1.bin)
b=$(wc -c < $o/s2.bin)
c=$(wc -c < $o/s3.bin)

if [ "$a" -ne 512 ]; then
    echo "s1 size $a, need 512"
    exit 1
fi
if [ "$b" -ne 8192 ]; then
    echo "s2 size $b, need 8192"
    exit 1
fi
if [ "$c" -lt 32 ] || [ "$c" -gt 393216 ]; then
    echo "s3 size $c invalid"
    exit 1
fi
raw_c=$c
pad=$(( (512 - c % 512) % 512 ))
if [ "$pad" -ne 0 ]; then
    truncate -s $((c + pad)) "$o/s3.bin"
fi
c=$(wc -c < "$o/s3.bin")
if [ "$c" -gt 393216 ]; then
    echo "s3 padded size $c invalid"
    exit 1
fi

dd if=/dev/zero of="$img" bs=512 count=2880 2>/dev/null
dd if="$o/s1.bin" of="$img" bs=512 seek=0 conv=notrunc 2>/dev/null
dd if="$o/s2.bin" of="$img" bs=512 seek=1 conv=notrunc 2>/dev/null
dd if="$o/s3.bin" of="$img" bs=512 seek=17 conv=notrunc 2>/dev/null

echo "ok: $img (s1=$a s2=$b s3=$c, payload=$raw_c)"