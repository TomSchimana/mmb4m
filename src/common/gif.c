/*-*****************************************************************************

MMBasic for Linux (MMB4L)

gif.c

Copyright 2021-2026 Geoff Graham, Peter Mather and Thomas Hugo Williams.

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

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "cstring.h"
#include "error.h"
#include "gif.h"
#include "graphics.h"
#include "path.h"
#include "utility.h"

#define GIF_MAX_SIDE  4096
#define GIF_MAX_CODES  4096

typedef struct { int x, y, w, h; } GifRect;

typedef struct {
    uint8_t *data;          // The file.
    size_t size;
    size_t pos;
    size_t first;           // Where the frames begin.
    int width, height;
    uint8_t palette[256 * 3];
    uint8_t background;     // Its colour in 'palette'.
    uint32_t *canvas;       // The image as it is now, 0 for what no frame has drawn.
    uint32_t *saved;        // As it was before a frame that is taken off again.
    GifRect frame;
    int disposal;           // What becomes of 'frame' before the next one.
    int transparent;        // The colour that is left out, -1 for none.
    uint32_t delay_ms;

    MmSurfaceId surface;
    int x, row;
    uint32_t next;          // When the next frame is due.
} Gif;

static Gif gif = { 0 };

static inline int gif_byte() {
    return gif.pos < gif.size ? gif.data[gif.pos++] : 0;
}

static inline int gif_word() {
    const int low = gif_byte();
    return low | (gif_byte() << 8);
}

/** Reads a colour table; the colours a short file does not have are black. */
static void gif_read_palette(uint8_t *palette, int count) {
    memset(palette, 0, 256 * 3);
    for (int i = 0; i < count * 3; ++i) palette[i] = gif_byte();
}

static void gif_skip_blocks() {
    for (int size; (size = gif_byte()) > 0; ) gif.pos += size;
}

/** The line of an interlaced image that comes n-th in the file. */
static int gif_interlaced(int n, int height) {
    static const int start[] = { 0, 4, 2, 1 }, step[] = { 8, 8, 4, 2 };
    for (int pass = 0; pass < 4; ++pass) {
        const int lines = (height - start[pass] + step[pass] - 1) / step[pass];
        if (n < lines) return start[pass] + n * step[pass];
        n -= max(lines, 0);
    }
    return height;
}

/** The next code of 'bits' bits from the data's blocks, -1 after the last. */
static int gif_code(int bits, uint32_t *buffer, int *count, int *block) {
    while (*count < bits) {
        if (*block == 0) *block = gif_byte();
        if (*block == 0 || gif.pos >= gif.size) {
            *block = -1;
            return -1;
        }
        *buffer |= (uint32_t) gif_byte() << *count;
        *count += 8;
        (*block)--;
    }
    const int code = *buffer & ((1 << bits) - 1);
    *buffer >>= bits;
    *count -= bits;
    return code;
}

/** Decodes the pixels of 'frame' onto the canvas. A file that ends early leaves the rest as it was. */
static void gif_read_pixels(const uint8_t *palette, bool interlaced) {
    static uint16_t prefix[GIF_MAX_CODES];
    static uint8_t suffix[GIF_MAX_CODES], stack[GIF_MAX_CODES + 1];
    const GifRect *f = &gif.frame;
    const int root = gif_byte();
    if (root < 1 || root > 8) {
        gif_skip_blocks();
        return;
    }
    const int clear = 1 << root, stop = clear + 1;
    int bits = root + 1, next = stop + 1, last = -1, first = 0;
    uint32_t buffer = 0;
    int count = 0, block = 0;
    const int64_t total = (int64_t) f->w * f->h;
    for (int i = 0; i < clear; ++i) suffix[i] = i;

    int column = 0, line = 0;
    uint32_t *row = NULL;
    for (int64_t done = 0; done < total; ) {
        int code = gif_code(bits, &buffer, &count, &block);
        if (code == -1 || code == stop) break;
        if (code == clear) {
            bits = root + 1;
            next = stop + 1;
            last = -1;
            continue;
        }
        if (code > next || (code == next && last == -1) || (last == -1 && code > stop)) break;

        // The string of the code, from its end; one just being made is the last and its first again.
        int depth = 0;
        const int whole = code;
        if (code == next) {
            stack[depth++] = first;
            code = last;
        }
        while (code >= clear) {
            stack[depth++] = suffix[code];
            code = prefix[code];
        }
        first = suffix[code];
        stack[depth++] = first;
        if (last != -1 && next < GIF_MAX_CODES) {
            prefix[next] = last;
            suffix[next++] = first;
            if (next == 1 << bits && bits < 12) bits++;
        }
        last = whole;

        while (depth > 0 && done < total) {
            if (column == 0) {
                const int y = f->y + (interlaced ? gif_interlaced(line, f->h) : line);
                row = y < gif.height ? gif.canvas + (size_t) y * gif.width : NULL;
            }
            const int index = stack[--depth], x = f->x + column;
            if (row && x < gif.width && index != gif.transparent) {
                const uint8_t *c = palette + index * 3;
                const uint32_t rgb = (c[0] << 16) | (c[1] << 8) | c[2];
                row[x] = rgb ? (rgb | 0xFF000000) : RGB_BLACK;
            }
            done++;
            if (++column == f->w) {
                column = 0;
                line++;
            }
        }
    }

    // To the end of the data's blocks.
    if (block > 0) gif.pos += block;
    if (block != -1) gif_skip_blocks();
}

/** Takes the last frame off the canvas, if the file wants it. */
static void gif_dispose() {
    const GifRect *f = &gif.frame;
    if (gif.disposal == 3 && gif.saved) {
        memcpy(gif.canvas, gif.saved, (size_t) gif.width * gif.height * sizeof(uint32_t));
    } else if (gif.disposal == 2) {
        const uint8_t *c = gif.palette + gif.background * 3;
        const uint32_t rgb = (c[0] << 16) | (c[1] << 8) | c[2];
        for (int y = f->y; y < min(f->y + f->h, gif.height); ++y) {
            uint32_t *row = gif.canvas + (size_t) y * gif.width;
            for (int x = f->x; x < min(f->x + f->w, gif.width); ++x) {
                row[x] = rgb ? (rgb | 0xFF000000) : RGB_BLACK;
            }
        }
    }
    gif.disposal = 0;
}

/** Puts the next frame on the canvas, false if there is none. */
static bool gif_next_frame() {
    int disposal = 0;
    int transparent = -1;
    uint32_t delay_ms = 0;
    while (gif.pos < gif.size) {
        const int kind = gif_byte();
        if (kind == '!') {
            if (gif_byte() == 0xF9) {
                const size_t start = gif.pos;
                const int size = gif_byte();
                if (size >= 4) {
                    const int flags = gif_byte();
                    disposal = (flags >> 2) & 7;
                    delay_ms = gif_word() * 10;
                    const int index = gif_byte();
                    transparent = flags & 1 ? index : -1;
                }
                gif.pos = start;
            }
            gif_skip_blocks();
        } else if (kind == ',') {
            gif_dispose();
            gif.frame.x = gif_word();
            gif.frame.y = gif_word();
            gif.frame.w = gif_word();
            gif.frame.h = gif_word();
            gif.disposal = disposal;
            gif.transparent = transparent;
            gif.delay_ms = delay_ms;
            const int flags = gif_byte();
            uint8_t local[256 * 3];
            if (flags & 0x80) gif_read_palette(local, 2 << (flags & 7));
            if (disposal == 3) {
                const size_t bytes = (size_t) gif.width * gif.height * sizeof(uint32_t);
                if (!gif.saved) gif.saved = malloc(bytes);
                if (gif.saved) memcpy(gif.saved, gif.canvas, bytes);
            }
            gif_read_pixels(flags & 0x80 ? local : gif.palette, flags & 0x40);
            return true;
        } else if (kind != 0) {
            return false;  // The end, or something that is no GIF.
        }
    }
    return false;
}

static void gif_draw(MmSurface *surface) {
    if (gif.x <= -gif.width || gif.row <= -gif.height) return;
    const int left = max(0, -gif.x), top = max(0, -gif.row);
    const int right = (int) min((int64_t) surface->width - gif.x, gif.width);
    const int bottom = (int) min((int64_t) surface->height - gif.row, gif.height);
    if (left >= right) return;
    for (int y = top; y < bottom; ++y) {
        memcpy(surface->pixels + (size_t) (gif.row + y) * surface->width + gif.x + left,
               gif.canvas + (size_t) y * gif.width + left, (right - left) * sizeof(uint32_t));
    }
    surface->dirty = true;
}

static void gif_update(uint32_t now) {
    if ((int32_t) (now - gif.next) < 0) return;
    if (!graphics_surface_exists(gif.surface)) {
        gif_stop();
        return;
    }
    if (!gif_next_frame()) {
        // From the beginning, on an empty canvas.
        gif.pos = gif.first;
        gif.disposal = 0;
        memset(gif.canvas, 0, (size_t) gif.width * gif.height * sizeof(uint32_t));
        if (!gif_next_frame()) {
            gif_stop();
            return;
        }
    }
    gif_draw(&graphics_surfaces[gif.surface]);
    // On time in the long run, but nothing is made up for after a pause.
    gif.next += gif.delay_ms;
    if ((int32_t) (now - gif.next) > 0) gif.next = now;
}

void gif_stop() {
    if (graphics_frame_task == gif_update) graphics_frame_task = NULL;
    free(gif.data);
    free(gif.canvas);
    free(gif.saved);
    memset(&gif, 0, sizeof(gif));
}

/** Reads the whole file, whose first frames are drawn while the program goes on. */
static MmResult gif_read_file(const char *filename) {
    errno = 0;
    FILE *f = fopen(filename, "rb");
    if (!f) return errno ? errno : kFileNotFound;
    MmResult result = kOk;
    if (fseek(f, 0, SEEK_END) != 0) result = errno;
    const long size = SUCCEEDED(result) ? ftell(f) : 0;
    rewind(f);
    if (SUCCEEDED(result) && size < 13) result = kImageInvalidFormat;
    if (SUCCEEDED(result)) {
        gif.data = malloc(size);
        if (!gif.data) result = kOutOfMemory;
    }
    if (SUCCEEDED(result)) gif.size = fread(gif.data, 1, size, f);
    fclose(f);
    return result;
}

static MmResult gif_open(const char *filename) {
    char _filename[STRINGSIZE];
    ON_FAILURE_RETURN(path_try_extension(filename, ".gif", _filename, STRINGSIZE));
    ON_FAILURE_RETURN(gif_read_file(_filename));
    if (gif.size < 13 || memcmp(gif.data, "GIF8", 4) != 0) return kImageInvalidFormat;
    gif.pos = 6;
    gif.width = gif_word();
    gif.height = gif_word();
    const int flags = gif_byte();
    gif.background = gif_byte();
    gif_byte();  // The shape of a pixel.
    if (gif.width < 1 || gif.height < 1) return kImageInvalidFormat;
    if (gif.width > GIF_MAX_SIDE || gif.height > GIF_MAX_SIDE) return kImageTooLarge;
    gif_read_palette(gif.palette, flags & 0x80 ? 2 << (flags & 7) : 0);
    gif.first = gif.pos;
    gif.canvas = calloc((size_t) gif.width * gif.height, sizeof(uint32_t));
    if (!gif.canvas) return kOutOfMemory;
    return gif_next_frame() ? kOk : kImageInvalidFormat;
}

/** Is there another frame after this one? */
static bool gif_has_more() {
    size_t pos = gif.pos;
    while (pos < gif.size && gif.data[pos] != ',' && gif.data[pos] != ';') {
        if (gif.data[pos] == '!') {
            pos += 2;
            while (pos < gif.size && gif.data[pos]) pos += gif.data[pos] + 1;
        } else if (gif.data[pos] != 0) {
            return false;
        }
        pos++;
    }
    return pos < gif.size && gif.data[pos] == ',';
}

MmResult gif_load(MmSurfaceId id, const char *filename, int x, int row) {
    gif_stop();
    if (!graphics_surface_exists(id)) return kGraphicsInvalidWriteSurface;
    const MmResult result = gif_open(filename);
    if (FAILED(result)) {
        gif_stop();
        return result;
    }
    gif.surface = id;
    gif.x = x;
    gif.row = row;
    gif_draw(&graphics_surfaces[id]);
    if (!gif_has_more()) {
        gif_stop();
        return kOk;
    }
    gif.next = SDL_GetTicks() + gif.delay_ms;
    graphics_frame_task = gif_update;
    return kOk;
}
