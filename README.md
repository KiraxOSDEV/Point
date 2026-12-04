# Point

Small x86-64 BIOS boot project.

## Build

Install NASM, GCC, GNU binutils, and `dd`, then run:

```sh
./build.sh
```

The bootloader sources and Stage 3 entry/linker files are in `boot/`.
Stage 3 is freestanding C; its VBE, framebuffer, and text drivers are in
`drivers/graphics/`. The build downsamples `assets/point.bmp` to RGB565 and
embeds it in Stage 3, centered on the VBE framebuffer. The resulting 1.44 MB
disk image is `out/po.img`.

Stage 3 keeps the boot debug blocks, framebuffer/text fallback, E820 map and
usable-memory report, plus the 32-entry exception handler.