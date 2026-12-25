/*-*****************************************************************************

MMBasic for Linux (MMB4L)

bmp_save.c

Copyright 2021-2025 Geoff Graham, Peter Mather and Thomas Hugo Williams.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holders nor the names of its contributors
   may be used to endorse or promote products derived from this software
   without specific prior written permission.

4. The name MMBasic be used when referring to the interpreter in any
   documentation and promotional material and the original copyright message
   be displayed  on the console at startup (additional copyright messages may
   be added).

5. All advertising materials mentioning features or use of this software must
   display the following acknowledgement: This product includes software
   developed by Geoff Graham, Peter Mather and Thomas Hugo Williams.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

*******************************************************************************/

// SAVE IMAGE without loss, as version 8 has it (Peter Mather's SaveImageRLE()): up to 16 colours make a
// 4-bit BMP and up to 256 an 8-bit one, each with its palette and RLE compression, more a 24-bit one.
// The colours are those the screen shows.

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "bmp_save.h"
#include "cstring.h"
#include "file_private.h"
#include "mmb4l.h"
#include "path.h"
#include "screen_colours.h"
#include "streamio.h"

#define HEADER_SIZE    54
#define PALETTE_SLOTS  512

typedef struct {
    uint32_t colours[256];
    int16_t slots[PALETTE_SLOTS];  // a hash table: an index into colours, -1 for none
    int count;
} Palette;

/** The colour's index, added if it is new; -1 if there are 256 others already. */
static int palette_index(Palette *palette, uint32_t colour) {
    unsigned h = (colour * 2654435761u) >> 23;
    while (palette->slots[h] >= 0) {
        if (palette->colours[palette->slots[h]] == colour) return palette->slots[h];
        h = (h + 1) & (PALETTE_SLOTS - 1);
    }
    if (palette->count == 256) return -1;
    palette->colours[palette->count] = colour;
    palette->slots[h] = (int16_t) palette->count;
    return palette->count++;
}

/**
 * A row of palette indices as RLE: a run as its count and the index (4 bits: in both nibbles), three or
 * more that are no run as 0, their number and the indices padded to a word, and 0, 0 at the row's end.
 */
static size_t rle_row(const uint8_t *in, int width, uint8_t *out, int bits) {
    size_t n = 0;
    int i = 0;
    while (i < width) {
        int run = 1;
        while (i + run < width && run < 255 && in[i + run] == in[i]) run++;
        if (run >= 2) {
            out[n++] = (uint8_t) run;
            out[n++] = bits == 4 ? (uint8_t) (in[i] << 4 | in[i]) : in[i];
            i += run;
            continue;
        }
        int k = 0;
        while (i + k < width && k < 255
                && !(i + k + 2 < width && in[i + k] == in[i + k + 1] && in[i + k] == in[i + k + 2])) k++;
        if (bits == 4 && k >= 3 && (k & 1)) k--;  // whole bytes only: some programs read no others
        if (k < 3) {
            for (; k > 0; --k, ++i) {
                out[n++] = 1;
                out[n++] = bits == 4 ? (uint8_t) (in[i] << 4) : in[i];
            }
            continue;
        }
        out[n++] = 0;
        out[n++] = (uint8_t) k;
        const size_t start = n;
        if (bits == 4) {
            for (int b = 0; b < k; b += 2) out[n++] = (uint8_t) (in[i + b] << 4 | in[i + b + 1]);
        } else {
            for (int b = 0; b < k; ++b) out[n++] = in[i + b];
        }
        if ((n - start) & 1) out[n++] = 0;
        i += k;
    }
    out[n++] = 0;
    out[n++] = 0;
    return n;
}

static void put_u32(uint8_t *p, uint32_t value) {
    for (int i = 0; i < 4; ++i) p[i] = (uint8_t) (value >> (8 * i));
}

typedef struct {
    const uint32_t *pixels;
    int stride, rows, x, y;
} Picture;

/** The colour at a place of the picture, black beyond its edges. */
static inline uint32_t colour_at(const Picture *picture, int column, int row) {
    const int64_t x = (int64_t) picture->x + column, y = (int64_t) picture->y + row;
    if (x < 0 || y < 0 || x >= picture->stride || y >= picture->rows) return 0;
    return picture->pixels[(size_t) y * picture->stride + x] & 0xFFFFFF;
}

static bool write_bmp(FILE *file, const Picture *picture, int width, int height, Palette *palette,
                      uint8_t *indices, uint8_t *out) {
    // The colours: given up at the 257th.
    bool few = true;
    memset(palette->slots, 0xFF, sizeof(palette->slots));
    for (int row = 0; few && row < height; ++row) {
        for (int i = 0; few && i < width; ++i) few = palette_index(palette, colour_at(picture, i, row)) >= 0;
    }
    const int bits = !few ? 24 : palette->count <= 16 ? 4 : 8;
    const uint32_t start = HEADER_SIZE + (few ? 4 * palette->count : 0);

    uint8_t header[HEADER_SIZE] = { 'B', 'M' };
    put_u32(header + 10, start);
    header[14] = 40;
    put_u32(header + 18, width);
    put_u32(header + 22, height);
    header[26] = 1;
    header[28] = (uint8_t) bits;
    header[30] = bits == 4 ? 2 : bits == 8 ? 1 : 0;  // BI_RLE4, BI_RLE8, BI_RGB
    put_u32(header + 38, 2835);  // 72 dots an inch
    put_u32(header + 42, 2835);
    if (few) put_u32(header + 46, palette->count);
    fwrite(header, 1, HEADER_SIZE, file);
    for (int i = 0; few && i < palette->count; ++i) {
        uint8_t entry[4];
        put_u32(entry, palette->colours[i]);
        fwrite(entry, 1, 4, file);
    }

    uint32_t size = 0;
    for (int row = height - 1; row >= 0; --row) {
        size_t n = 0;
        if (few) {
            for (int i = 0; i < width; ++i) {
                indices[i] = (uint8_t) palette_index(palette, colour_at(picture, i, row));
            }
            n = rle_row(indices, width, out, bits);
            if (row == 0) {  // the end of the picture
                out[n++] = 0;
                out[n++] = 1;
            }
        } else {
            for (int i = 0; i < width; ++i) {
                const uint32_t colour = colour_at(picture, i, row);
                out[n++] = (uint8_t) colour;
                out[n++] = (uint8_t) (colour >> 8);
                out[n++] = (uint8_t) (colour >> 16);
            }
            while (n & 3) out[n++] = 0;
        }
        fwrite(out, 1, n, file);
        size += (uint32_t) n;
    }

    uint8_t value[4];
    put_u32(value, start + size);
    if (fseek(file, 2, SEEK_SET) != 0) return false;
    fwrite(value, 1, 4, file);
    put_u32(value, size);
    if (fseek(file, 34, SEEK_SET) != 0) return false;
    fwrite(value, 1, 4, file);
    return !ferror(file);
}

MmResult bmp_save(const MmSurface *surface, const char *filename, int x, int y, int width, int height) {
    if (!surface || surface->type == kGraphicsNone) return kGraphicsInvalidReadSurface;
    if (width < 1 || height < 1) return kGraphicsSaveBitmapFailed;
    // The CMM2's framebuffer may be larger than a window.
    if (width > max(WINDOW_MAX_WIDTH, surface->width) || height > max(WINDOW_MAX_HEIGHT, surface->height)) {
        return kImageTooLarge;
    }

    char name[STRINGSIZE];
    if (FAILED(cstring_cpy(name, filename, sizeof(name)))) return kFilenameTooLong;
    if (cstring_casecmp(path_get_extension(name), ".bmp") != 0
            && FAILED(cstring_cat(name, ".bmp", sizeof(name)))) return kFilenameTooLong;

    const int fnbr = streamio_find_free();
    ON_FAILURE_RETURN(streamio_open(name, "wb", fnbr));

    Palette *palette = calloc(1, sizeof(Palette));
    uint8_t *indices = malloc(width);
    uint8_t *out = malloc((size_t) width * 3 + 16);
    MmResult result = kOk;
    if (!palette || !indices || !out) {
        result = kOutOfMemory;
    } else {
        const Picture picture = {
            .pixels = screen_colours_apply(surface->pixels, surface->width, surface->height),
            .stride = surface->width, .rows = surface->height, .x = x, .y = y };
        if (!write_bmp(file_table[fnbr].file_ptr, &picture, width, height, palette, indices, out)) {
            result = kGraphicsSaveBitmapFailed;
        }
    }
    free(palette);
    free(indices);
    free(out);
    const MmResult closed = streamio_close(fnbr);
    return FAILED(result) ? result : closed;
}
