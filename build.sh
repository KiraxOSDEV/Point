#!/bin/sh
set -e
cd "$(dirname "$0")"

o=out
img=$o/po.img
mkdir -p $o

nasm -f bin stage1.asm -o $o/s1.bin
nasm -f bin stage2.asm -o $o/s2.bin
nasm -f bin stage3.asm -o $o/s3.bin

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
if [ $((c % 512)) -ne 0 ] || [ "$c" -gt 393216 ]; then
    echo "s3 size $c invalid"
    exit 1
fi

dd if=/dev/zero of=$img bs=512 count=2880 2>/dev/null
dd if=$o/s1.bin of=$img bs=512 seek=0 conv=notrunc 2>/dev/null
dd if=$o/s2.bin of=$img bs=512 seek=1 conv=notrunc 2>/dev/null
dd if=$o/s3.bin of=$img bs=512 seek=17 conv=notrunc 2>/dev/null

echo "ok: $img (s1=$a s2=$b s3=$c)"
