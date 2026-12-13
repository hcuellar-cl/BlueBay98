#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <stdlib.h>
#include <string.h>

/* VA: 0x004525dc (header parse) + VA: 0x00452918 (asset_decode_pcx_8bit) */
int asset_load_pcx(const char *path, PcxImage *out_img)
{
    uint8_t *raw;
    size_t raw_size = 0;
    PcxHeader hdr;
    uint32_t width, height;
    size_t decoded_bytes, rle_end, pos, out_pos;
    uint8_t *pixels;

    if (!path || !out_img) {
        return -1;
    }
    memset(out_img, 0, sizeof(*out_img));

    raw = pal_fs_read_all(path, &raw_size);
    if (!raw) {
        return -1;
    }
    if (raw_size < sizeof(PcxHeader)) {
        free(raw);
        return -1;
    }

    memcpy(&hdr, raw, sizeof(PcxHeader));
    if (hdr.manufacturer != 0x0A || hdr.version != 0x05 || hdr.bits_per_pixel != 8) {
        free(raw);
        return -1;
    }
    if (hdr.num_planes != 1 && hdr.num_planes != 3) {
        /* Matches original "mode 16 couleurs non gere" check at 0x00452918 */
        free(raw);
        return -1;
    }
    if (hdr.xmax < hdr.xmin || hdr.ymax < hdr.ymin || hdr.bytes_per_line == 0) {
        free(raw);
        return -1;
    }

    width  = (uint32_t)(hdr.xmax - hdr.xmin) + 1U;
    height = (uint32_t)(hdr.ymax - hdr.ymin) + 1U;
    decoded_bytes = (size_t)hdr.num_planes * (size_t)hdr.bytes_per_line * (size_t)height;

    out_img->width          = (uint16_t)width;
    out_img->height         = (uint16_t)height;
    out_img->num_planes     = hdr.num_planes;
    out_img->bytes_per_line = hdr.bytes_per_line;

    /* Edge case: header-only placeholder (svjeux/images/image.pcx = exactly 128 B) */
    if (raw_size == sizeof(PcxHeader)) {
        out_img->is_header_only = 1;
        out_img->pixels = (uint8_t *)calloc(1, decoded_bytes);
        if (!out_img->pixels) {
            free(raw);
            return -1;
        }
        out_img->pixels_size = decoded_bytes;
        free(raw);
        return 0;
    }

    /* Gate 769-byte VGA palette check strictly on num_planes == 1 (fixes Cgratte.PCX 0x0C) */
    rle_end = raw_size;
    if (hdr.num_planes == 1 && raw_size >= sizeof(PcxHeader) + 769U) {
        if (raw[raw_size - 769U] == 0x0C) {
            out_img->has_palette = 1;
            memcpy(out_img->palette_rgb, raw + (raw_size - 768U), 768U);
            rle_end = raw_size - 769U;
        }
    }

    pixels = (uint8_t *)calloc(1, decoded_bytes);
    if (!pixels) {
        free(raw);
        return -1;
    }

    if (hdr.encoding == 0) {
        size_t copy_n = rle_end - sizeof(PcxHeader);
        if (copy_n > decoded_bytes) {
            copy_n = decoded_bytes;
        }
        memcpy(pixels, raw + sizeof(PcxHeader), copy_n);
    } else {
        pos = sizeof(PcxHeader);
        out_pos = 0;
        while (out_pos < decoded_bytes && pos < rle_end) {
            uint8_t b = raw[pos++];
            if ((b & 0xC0U) == 0xC0U) {
                uint32_t run = (uint32_t)(b & 0x3FU);
                uint8_t val;
                uint32_t k;
                if (pos >= rle_end) {
                    free(pixels);
                    free(raw);
                    return -1;
                }
                val = raw[pos++];
                for (k = 0; k < run && out_pos < decoded_bytes; ++k) {
                    pixels[out_pos++] = val;
                }
            } else {
                pixels[out_pos++] = b;
            }
        }
        if (out_pos != decoded_bytes) {
            free(pixels);
            free(raw);
            return -1;
        }
    }

    out_img->pixels      = pixels;
    out_img->pixels_size = decoded_bytes;
    free(raw);
    return 0;
}

void asset_free_pcx(PcxImage *img)
{
    if (!img) {
        return;
    }
    free(img->pixels);
    memset(img, 0, sizeof(*img));
}

/* VA: 0x0045341b (asset_read_pcx_a: loads PCX & updates 6-bit DAC g_vga_palette_6bit[3..767]) */
int asset_read_pcx_a(const char *path)
{
    PcxImage img;
    int i;

    memset(g_vga_palette_6bit, 0, sizeof(g_vga_palette_6bit));
    if (asset_load_pcx(path, &img) != 0) {
        return -1;
    }
    if (img.has_palette) {
        /* Original skips color index 0 (starts at byte offset 3) and shifts >> 2 */
        for (i = 3; i < 768; ++i) {
            g_vga_palette_6bit[i] = (uint8_t)(img.palette_rgb[i] >> 2);
        }
        for (i = 0; i < 256; ++i) {
            uint16_t r5 = (uint16_t)(img.palette_rgb[i * 3 + 0] >> 3);
            uint16_t g5 = (uint16_t)(img.palette_rgb[i * 3 + 1] >> 3);
            uint16_t b5 = (uint16_t)(img.palette_rgb[i * 3 + 2] >> 3);
            g_palette_rgb555[i] = (uint16_t)((r5 << 10) | (g5 << 5) | b5);
        }
    }
    asset_free_pcx(&img);
    return 0;
}

/* VA: 0x004534ed (asset_read_pcx_b: decodes PCX scanlines directly to caller buffer) */
int asset_read_pcx_b(const char *path, uint8_t *dst_buf, size_t dst_cap)
{
    PcxImage img;

    if (!path || !dst_buf) {
        return -1;
    }
    if (asset_load_pcx(path, &img) != 0) {
        return -1;
    }
    if (img.pixels_size > dst_cap) {
        asset_free_pcx(&img);
        return -1;
    }
    memcpy(dst_buf, img.pixels, img.pixels_size);
    asset_free_pcx(&img);
    return 0;
}
