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

The BMP converter accepts indexed 1/4/8-bit and RGB 16/24/32-bit images,
including 16/32-bit bitfields and 8-bit RLE. Other compressed BMP formats
are not supported; the converter reports the actual bit depth and
compression mode if encountered.

Stage 3 keeps the boot debug blocks, framebuffer/text fallback, E820 map and
usable-memory report, plus the 32-entry exception handler.

The physical memory manager is in `drivers/memory/pmm.c`. It uses the Stage 2
E820 map, allocates page-aligned contiguous ranges from usable memory, keeps
reserved and ACPI ranges unavailable, zeroes allocations, and tracks matching
`pmm_free` calls. The current identity page tables map physical addresses below
4 GiB, so PMM only allocates from that directly addressable range and reports
any usable E820 memory above 4 GiB as unmapped. Stage 3 runs a one-page
allocate/zero/free smoke test during boot.