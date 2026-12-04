#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define MAX_SIDE 256u
#define BMP_BI_RGB 0u
#define BMP_BI_RLE8 1u
#define BMP_BI_BITFIELDS 3u
#define BMP_BI_ALPHABITFIELDS 6u

static uint16_t read_u16le(const uint8_t *bytes) {
    return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static uint32_t read_u32le(const uint8_t *bytes) {
    return (uint32_t)bytes[0] |
           ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static int32_t read_i32le(const uint8_t *bytes) {
    return (int32_t)read_u32le(bytes);
}

static int write_u16le(FILE *file, uint16_t value) {
    const uint8_t bytes[2] = {
        (uint8_t)value,
        (uint8_t)(value >> 8)
    };
    return fwrite(bytes, sizeof(bytes), 1, file) == 1;
}

static uint8_t mask_to_u8(uint32_t pixel, uint32_t mask) {
    uint32_t shift = 0;
    while (((mask >> shift) & 1u) == 0) {
        ++shift;
    }

    const uint32_t maximum = mask >> shift;
    const uint32_t component = (pixel & mask) >> shift;
    return (uint8_t)(((uint64_t)component * 255 + maximum / 2) / maximum);
}

static int valid_mask(uint32_t mask) {
    if (mask == 0) {
        return 0;
    }

    uint32_t shift = 0;
    while (((mask >> shift) & 1u) == 0) {
        ++shift;
    }
    const uint32_t normalized = mask >> shift;
    return (normalized & (normalized + 1)) == 0;
}

static int decode_rle8(const uint8_t *encoded,
                       size_t encoded_size,
                       uint32_t width,
                       uint32_t height,
                       uint32_t palette_entries,
                       uint8_t *pixels) {
    size_t input = 0;
    uint32_t x = 0;
    uint32_t y = 0;
    int end_of_bitmap = 0;

    while (input < encoded_size) {
        if (encoded_size - input < 2) {
            return 0;
        }
        const uint8_t count = encoded[input++];
        const uint8_t value = encoded[input++];

        if (count != 0) {
            if (y >= height || count > width - x ||
                value >= palette_entries) {
                return 0;
            }
            for (uint32_t i = 0; i < count; ++i) {
                pixels[(size_t)y * width + x++] = value;
            }
            continue;
        }

        if (value == 0) {
            if (y >= height) {
                return 0;
            }
            x = 0;
            ++y;
        } else if (value == 1) {
            end_of_bitmap = 1;
            break;
        } else if (value == 2) {
            if (encoded_size - input < 2) {
                return 0;
            }
            const uint32_t delta_x = encoded[input++];
            const uint32_t delta_y = encoded[input++];
            if (x > width || delta_x > width - x ||
                y > height || delta_y > height - y) {
                return 0;
            }
            x += delta_x;
            y += delta_y;
        } else {
            const uint32_t absolute_count = value;
            if (y >= height || absolute_count > width - x ||
                absolute_count > encoded_size - input) {
                return 0;
            }
            for (uint32_t i = 0; i < absolute_count; ++i) {
                const uint8_t palette_index = encoded[input++];
                if (palette_index >= palette_entries) {
                    return 0;
                }
                pixels[(size_t)y * width + x++] = palette_index;
            }
            if ((absolute_count & 1) != 0) {
                if (input >= encoded_size) {
                    return 0;
                }
                ++input;
            }
        }
    }

    return end_of_bitmap;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: bmp_to_rgb565 input.bmp output.bin\n");
        return 2;
    }

    FILE *input = fopen(argv[1], "rb");
    if (input == NULL) {
        perror(argv[1]);
        return 1;
    }
    if (fseek(input, 0, SEEK_END) != 0) {
        perror("fseek");
        fclose(input);
        return 1;
    }
    const long input_size_long = ftell(input);
    if (input_size_long < 54 || fseek(input, 0, SEEK_SET) != 0) {
        fprintf(stderr, "invalid or truncated BMP file\n");
        fclose(input);
        return 1;
    }

    const size_t input_size = (size_t)input_size_long;
    uint8_t *file_bytes = malloc(input_size);
    if (file_bytes == NULL) {
        fprintf(stderr, "not enough memory to read BMP\n");
        fclose(input);
        return 1;
    }
    if (fread(file_bytes, 1, input_size, input) != input_size) {
        fprintf(stderr, "failed to read BMP file\n");
        free(file_bytes);
        fclose(input);
        return 1;
    }
    fclose(input);

    const uint32_t pixel_offset = read_u32le(file_bytes + 10);
    const uint32_t dib_size = read_u32le(file_bytes + 14);
    if (file_bytes[0] != 'B' || file_bytes[1] != 'M' ||
        dib_size < 40 || dib_size > input_size - 14) {
        fprintf(stderr, "invalid or unsupported BMP header\n");
        free(file_bytes);
        return 1;
    }

    const int32_t signed_width = read_i32le(file_bytes + 18);
    const int32_t signed_height = read_i32le(file_bytes + 22);
    const uint16_t planes = read_u16le(file_bytes + 26);
    const uint16_t bits_per_pixel = read_u16le(file_bytes + 28);
    const uint32_t compression = read_u32le(file_bytes + 30);

    if (signed_width <= 0 ||
        signed_height == 0 || signed_height == INT32_MIN ||
        planes != 1) {
        fprintf(stderr, "invalid BMP dimensions or planes\n");
        free(file_bytes);
        return 1;
    }

    const int indexed = bits_per_pixel == 1 ||
                        bits_per_pixel == 4 ||
                        bits_per_pixel == 8;
    const int direct_color = bits_per_pixel == 16 ||
                             bits_per_pixel == 24 ||
                             bits_per_pixel == 32;
    const int rle8 = bits_per_pixel == 8 && compression == BMP_BI_RLE8;
    const int bitfields = compression == BMP_BI_BITFIELDS ||
                          compression == BMP_BI_ALPHABITFIELDS;
    if ((!indexed && !direct_color) ||
        (compression != BMP_BI_RGB &&
         !rle8 &&
         !(bitfields && (bits_per_pixel == 16 || bits_per_pixel == 32)))) {
        fprintf(stderr,
                "unsupported BMP format: %u bpp, compression=%u; "
                "supports indexed 1/4/8-bit and RGB 16/24/32-bit "
                "(including RLE8 and 16/32-bit bitfields)\n",
                bits_per_pixel, compression);
        free(file_bytes);
        return 1;
    }

    const uint32_t source_width = (uint32_t)signed_width;
    const uint32_t source_height =
        signed_height < 0 ? (uint32_t)-signed_height : (uint32_t)signed_height;
    const uint64_t row_bits = (uint64_t)source_width * bits_per_pixel;
    const uint64_t row_stride = ((row_bits + 31) / 32) * 4;
    const uint64_t source_bytes = row_stride * source_height;
    if (pixel_offset > input_size) {
        fprintf(stderr, "BMP pixel data offset is outside the file\n");
        free(file_bytes);
        return 1;
    }
    if ((!rle8 && source_bytes > input_size - pixel_offset) ||
        (rle8 && signed_height < 0)) {
        fprintf(stderr, rle8
            ? "RLE8 BMP must use bottom-up row order\n"
            : "BMP pixel data is truncated\n");
        free(file_bytes);
        return 1;
    }
    if (rle8 && bits_per_pixel != 8) {
        fprintf(stderr, "BMP pixel data is truncated\n");
        free(file_bytes);
        return 1;
    }

    uint32_t palette_entries = 0;
    uint32_t palette_offset = 0;
    if (indexed) {
        const uint32_t colors_used = read_u32le(file_bytes + 46);
        const uint32_t maximum_entries = 1u << bits_per_pixel;
        palette_entries = colors_used == 0 ? maximum_entries : colors_used;
        palette_offset = 14 + dib_size;
        const uint64_t palette_end =
            (uint64_t)palette_offset + (uint64_t)palette_entries * 4;
        if (palette_entries > maximum_entries ||
            palette_end > pixel_offset ||
            palette_end > input_size) {
            fprintf(stderr, "invalid or truncated BMP color table\n");
            free(file_bytes);
            return 1;
        }
    }

    uint8_t *rle_pixels = NULL;
    if (rle8) {
        const uint64_t raster_size =
            (uint64_t)source_width * source_height;
        const uint32_t declared_size = read_u32le(file_bytes + 34);
        const size_t encoded_size = declared_size == 0
            ? input_size - pixel_offset
            : declared_size;
        if (raster_size > SIZE_MAX ||
            encoded_size > input_size - pixel_offset) {
            fprintf(stderr, "RLE8 BMP pixel data is truncated or too large\n");
            free(file_bytes);
            return 1;
        }
        rle_pixels = calloc((size_t)raster_size, 1);
        if (rle_pixels == NULL) {
            fprintf(stderr, "not enough memory to decode RLE8 BMP\n");
            free(file_bytes);
            return 1;
        }
        if (!decode_rle8(file_bytes + pixel_offset, encoded_size,
                         source_width, source_height, palette_entries,
                         rle_pixels)) {
            fprintf(stderr, "invalid or truncated BMP RLE8 pixel stream\n");
            free(rle_pixels);
            free(file_bytes);
            return 1;
        }
    }

    uint32_t red_mask = 0x00FF0000;
    uint32_t green_mask = 0x0000FF00;
    uint32_t blue_mask = 0x000000FF;
    if (bits_per_pixel == 16 && compression == BMP_BI_RGB) {
        red_mask = 0x00007C00;
        green_mask = 0x000003E0;
        blue_mask = 0x0000001F;
    } else if (bitfields) {
        const uint32_t mask_offset =
            dib_size >= 52 ? 14 + 40 : 14 + dib_size;
        const uint32_t mask_count =
            compression == BMP_BI_ALPHABITFIELDS ? 4 : 3;
        const uint64_t masks_end =
            (uint64_t)mask_offset + (uint64_t)mask_count * 4;
        if (masks_end > pixel_offset || masks_end > input_size) {
            fprintf(stderr, "BMP bitfield masks are missing or truncated\n");
            free(file_bytes);
            return 1;
        }
        red_mask = read_u32le(file_bytes + mask_offset);
        green_mask = read_u32le(file_bytes + mask_offset + 4);
        blue_mask = read_u32le(file_bytes + mask_offset + 8);
        if (!valid_mask(red_mask) || !valid_mask(green_mask) ||
            !valid_mask(blue_mask) ||
            (red_mask & green_mask) != 0 ||
            (red_mask & blue_mask) != 0 ||
            (green_mask & blue_mask) != 0) {
            fprintf(stderr, "BMP has invalid RGB bitfield masks\n");
            free(file_bytes);
            return 1;
        }
    }

    uint32_t output_width;
    uint32_t output_height;
    if (source_width >= source_height) {
        output_width = MAX_SIDE;
        output_height = (uint32_t)(
            ((uint64_t)source_height * MAX_SIDE + source_width / 2) /
            source_width);
    } else {
        output_height = MAX_SIDE;
        output_width = (uint32_t)(
            ((uint64_t)source_width * MAX_SIDE + source_height / 2) /
            source_height);
    }
    if (output_width == 0) {
        output_width = 1;
    }
    if (output_height == 0) {
        output_height = 1;
    }

    FILE *output = fopen(argv[2], "wb");
    if (output == NULL) {
        perror(argv[2]);
        free(rle_pixels);
        free(file_bytes);
        return 1;
    }
    int success = write_u16le(output, (uint16_t)output_width) &&
                  write_u16le(output, (uint16_t)output_height);

    for (uint32_t y = 0; success && y < output_height; ++y) {
        const uint32_t source_y = y * source_height / output_height;
        const uint32_t row = signed_height > 0
            ? source_height - 1 - source_y
            : source_y;
        const uint8_t *source_row = rle8
            ? rle_pixels + (size_t)row * source_width
            : file_bytes + pixel_offset + row * row_stride;

        for (uint32_t x = 0; x < output_width; ++x) {
            const uint32_t source_x = x * source_width / output_width;
            uint8_t red8;
            uint8_t green8;
            uint8_t blue8;

            if (indexed) {
                uint32_t palette_index;
                if (bits_per_pixel == 8) {
                    palette_index = source_row[source_x];
                } else if (bits_per_pixel == 4) {
                    const uint8_t packed = source_row[source_x / 2];
                    palette_index = (source_x & 1)
                        ? packed & 0x0F
                        : packed >> 4;
                } else {
                    const uint8_t packed = source_row[source_x / 8];
                    palette_index =
                        (packed >> (7 - (source_x & 7))) & 1;
                }
                if (palette_index >= palette_entries) {
                    fprintf(stderr, "BMP pixel refers outside its palette\n");
                    success = 0;
                    break;
                }
                const uint8_t *entry =
                    file_bytes + palette_offset + palette_index * 4;
                blue8 = entry[0];
                green8 = entry[1];
                red8 = entry[2];
            } else if (bits_per_pixel == 24) {
                const uint8_t *pixel = source_row + source_x * 3;
                blue8 = pixel[0];
                green8 = pixel[1];
                red8 = pixel[2];
            } else {
                const uint8_t *pixel = source_row +
                    source_x * (bits_per_pixel / 8);
                const uint32_t value = bits_per_pixel == 16
                    ? read_u16le(pixel)
                    : read_u32le(pixel);
                red8 = mask_to_u8(value, red_mask);
                green8 = mask_to_u8(value, green_mask);
                blue8 = mask_to_u8(value, blue_mask);
            }

            const uint16_t red = red8 >> 3;
            const uint16_t green = green8 >> 2;
            const uint16_t blue = blue8 >> 3;
            const uint16_t rgb565 =
                (uint16_t)((red << 11) | (green << 5) | blue);
            if (!write_u16le(output, rgb565)) {
                success = 0;
                break;
            }
        }
    }

    if (fclose(output) != 0) {
        success = 0;
    }
    free(rle_pixels);
    free(file_bytes);
    if (!success) {
        fprintf(stderr, "failed to write converted logo\n");
        return 1;
    }

    printf("logo: %ux%u RGB565 (from %ux%u, %u bpp BMP)\n",
           output_width, output_height, source_width, source_height,
           bits_per_pixel);
    return 0;
}
