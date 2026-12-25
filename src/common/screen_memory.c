/*-*****************************************************************************

MMBasic for Linux (MMB4L)

screen_memory.c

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

#include <string.h>

#include "features.h"
#include "mmb4l.h"
#include "screen_colours.h"
#include "screen_memory.h"
#include "utility.h"

// Above every address a program of this computer can have, and exact in a floating point number.
#define SCREEN_BASE  ((uint64_t) 1 << 48)
#define SCREEN_SIZE  ((uint64_t) 1 << 25)  // for each surface

/** How a surface's pixels lie in the device's memory. */
typedef struct {
    MmSurface *surface;
    int bits;     // 1, 4, 8, 12, 16, 32, or 15 for the PicoMite's RGB555; 0 for no memory
    int stride;   // bytes from one row to the next
    int repeats;  // the CMM2 holds the rows shown in some modes twice
} Layout;

static int bits_of_screen(void) {
    switch (mmb_features.graphics_type) {
        case kGraphicsTypeCmm2:
            return graphics_cmm2_get_bits();
        case kGraphicsTypePicomiteLcd:
            return 4;
        case kGraphicsTypePicomiteVga:
            return graphics_mode == 1 ? 1 : 4;
        case kGraphicsTypePicomiteHdmi:
            return graphics_mode == 1 ? 1 : graphics_mode == 4 ? 15 : graphics_mode == 5 ? 8 : 4;
        default:
            return 0;
    }
}

static bool cmm2_repeats_rows(MmSurfaceId id, int bits) {
    static const uint8_t modes[] = { 3, 5, 6, 7, 12, 13, 17 };
    return mmb_features.graphics_type == kGraphicsTypeCmm2 && (id == 0 || (id == 1 && bits == 12))
            && memchr(modes, (int) graphics_mode, sizeof(modes));
}

static Layout get_layout(MmSurfaceId id) {
    Layout layout = { 0 };
    if (!graphics_surface_exists(id)) return layout;
    layout.surface = &graphics_surfaces[id];
    layout.bits = bits_of_screen();
    const int width = layout.surface->width;
    layout.stride = layout.bits == 15 || layout.bits == 12 ? width * 2 : (width * layout.bits + 7) / 8;
    layout.repeats = cmm2_repeats_rows(id, layout.bits) ? 2 : 1;
    return layout;
}

/** The value a pixel has in a depth. */
static uint32_t encode(uint32_t c, int bits) {
    const uint32_t a = c >> 24, r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
    switch (bits) {
        case 1:  return (c & 0xFFFFFF) != 0;
        case 4:  return ((r >> 7) << 3) | ((g >> 6) << 1) | (b >> 7);
        case 8:  return (r & 0xE0) | ((g & 0xE0) >> 3) | (b >> 6);
        case 12: return ((a >> 4) << 12) | ((r >> 4) << 8) | (g & 0xF0) | (b >> 4);
        case 15: return ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3);
        case 16: return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
        default: return c;
    }
}

static uint32_t decode(uint32_t n, int bits) {
    switch (bits) {
        case 1:  return n ? RGB_WHITE : RGB_BLACK;
        case 4:  return (uint32_t) GRAPHICS_RGB121_COLOURS[n];
        case 8:  return (uint32_t) screen_colours_default(kPalette256, n);
        case 12: return ((n >> 12) * 17) << 24 | (((n >> 8) & 15) * 17) << 16
                      | (((n >> 4) & 15) * 17) << 8 | (n & 15) * 17;
        case 15: n = ((n & 0x7FE0) << 1) | (n & 0x1F); break;
        case 16: break;
        default: return n;
    }
    const uint32_t rgb = (n >> 11) << 19 | ((n >> 5) & 0x3F) << 10 | (n & 0x1F) << 3;
    return rgb ? 0xFF000000 | rgb : 0;
}

uintptr_t screen_memory_address(MmSurfaceId id) {
#if UINTPTR_MAX > 0xFFFFFFFF
    return get_layout(id).bits ? SCREEN_BASE + SCREEN_SIZE * id : 0;
#else
    return 0;
#endif
}

bool screen_memory_has(uintptr_t address) {
    return (uint64_t) address >= SCREEN_BASE
            && (uint64_t) address < SCREEN_BASE + SCREEN_SIZE * GRAPHICS_MAX_SURFACES;
}

/** The pixel, or the first of several, that a byte is part of; NULL past the end of the surface. */
static uint32_t *find_pixel(const Layout *layout, uint64_t offset, int *first, int *count) {
    if (!layout->bits) return NULL;
    const uint64_t y = offset / layout->stride / layout->repeats;
    if (y >= (uint64_t) layout->surface->height) return NULL;
    const int column = offset % layout->stride;
    int x;
    if (layout->bits < 8) {
        *count = 8 / layout->bits;
        *first = 0;
        x = column * *count;
        *count = min(*count, layout->surface->width - x);
    } else {
        const int bytes = layout->bits == 8 ? 1 : layout->bits == 32 ? 4 : 2;
        *count = 1;
        *first = column % bytes;
        x = column / bytes;
    }
    return &layout->surface->pixels[y * layout->surface->width + x];
}

static uint8_t read_byte(const Layout *layout, uint64_t offset) {
    int first, count;
    const uint32_t *pixel = find_pixel(layout, offset, &first, &count);
    if (!pixel) return 0;
    if (layout->bits >= 8) return encode(*pixel, layout->bits) >> (first * 8);
    uint8_t byte = 0;
    for (int i = 0; i < count; i++) byte |= encode(pixel[i], layout->bits) << (i * layout->bits);
    return byte;
}

/** A pixel whose value stays the same keeps the colour it was drawn in. */
static void set_pixel(uint32_t *pixel, uint32_t value, int bits) {
    if (encode(*pixel, bits) != value) *pixel = decode(value, bits);
}

static void write_byte(const Layout *layout, uint64_t offset, uint8_t byte) {
    int first, count;
    uint32_t *pixel = find_pixel(layout, offset, &first, &count);
    if (!pixel) return;
    if (layout->bits >= 8) {
        const uint32_t others = encode(*pixel, layout->bits) & ~((uint32_t) 0xFF << (first * 8));
        set_pixel(pixel, others | (uint32_t) byte << (first * 8), layout->bits);
        return;
    }
    const int mask = (1 << layout->bits) - 1;
    for (int i = 0; i < count; i++) {
        set_pixel(&pixel[i], (byte >> (i * layout->bits)) & mask, layout->bits);
    }
}

void memory_read(void *to, uintptr_t from, size_t n) {
    if (!screen_memory_has(from)) {
        memmove(to, (const void *) from, n);
        return;
    }
    const uint64_t offset = ((uint64_t) from - SCREEN_BASE) % SCREEN_SIZE;
    const Layout layout = get_layout(((uint64_t) from - SCREEN_BASE) / SCREEN_SIZE);
    for (size_t i = 0; i < n; i++) ((uint8_t *) to)[i] = read_byte(&layout, offset + i);
}

void memory_write(uintptr_t to, const void *from, size_t n) {
    if (!screen_memory_has(to)) {
        memmove((void *) to, from, n);
        return;
    }
    const uint64_t offset = ((uint64_t) to - SCREEN_BASE) % SCREEN_SIZE;
    const Layout layout = get_layout(((uint64_t) to - SCREEN_BASE) / SCREEN_SIZE);
    for (size_t i = 0; i < n; i++) write_byte(&layout, offset + i, ((const uint8_t *) from)[i]);
    if (layout.surface) layout.surface->dirty = true;
}
