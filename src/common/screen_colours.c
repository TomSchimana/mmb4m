/*-*****************************************************************************

MMBasic for Linux (MMB4L)

screen_colours.c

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

#include <stdlib.h>
#include <string.h>

#include "screen_colours.h"

#define TILE_WIDTH    8
#define TILE_COLUMNS  256  // 2048 pixels
#define TILE_ROWS     256
#define TILE_HAS_FG   1
#define TILE_HAS_BG   2

typedef struct {
    uint32_t fg, bg;
    uint8_t has;
} Tile;

static PaletteKind palette_kind = kPaletteNone;
static uint32_t pending[256], active[256];
static bool pending_mapped[256], active_mapped[256];
static bool mapping = false;

static Tile *tiles = NULL;  // TILE_COLUMNS * TILE_ROWS, once one is coloured
static bool tiling = false;
static int tile_height = 12;

static uint32_t *shown = NULL;
static size_t shown_size = 0;

void screen_colours_reset(void) {
    screen_colours_map_reset();
    screen_colours_tiles_reset();
    tile_height = 12;
}

void screen_colours_map_reset(void) {
    memset(pending_mapped, 0, sizeof(pending_mapped));
    memset(active_mapped, 0, sizeof(active_mapped));
    mapping = false;
}

MmGraphicsColour screen_colours_default(PaletteKind kind, int n) {
    const uint32_t rgb = kind == kPalette16
            ? ((n & 8) << 20) | ((n & 6) << 13) | ((n & 1) << 7)
            : ((n & 0xE0) << 16) | ((n & 0x1C) << 11) | ((n & 3) << 6);
    return rgb ? rgb | 0xFF000000 : 0;  // as RGB() gives black
}

/** The number a colour has in a palette. */
static inline int number_of(PaletteKind kind, uint32_t colour) {
    const int r = (colour >> 16) & 0xFF;
    const int g = (colour >> 8) & 0xFF;
    const int b = colour & 0xFF;
    if (kind == kPalette16) return ((r >> 7) << 3) | ((g >> 6) << 1) | (b >> 7);
    return (r >> 5 << 5) | (g >> 5 << 2) | (b >> 6);
}

void screen_colours_map(PaletteKind kind, int n, MmGraphicsColour colour) {
    if (kind != palette_kind) {
        screen_colours_map_reset();
        palette_kind = kind;
    }
    pending[n] = (uint32_t) colour | 0xFF000000;
    pending_mapped[n] = true;
}

void screen_colours_commit(void) {
    memcpy(active, pending, sizeof(active));
    memcpy(active_mapped, pending_mapped, sizeof(active_mapped));
    mapping = false;
    for (int i = 0; i < 256; i++) mapping = mapping || active_mapped[i];
}

void screen_colours_tiles_reset(void) {
    if (tiles) memset(tiles, 0, TILE_COLUMNS * TILE_ROWS * sizeof(Tile));
    tiling = false;
}

void screen_colours_tile_height(int height) {
    screen_colours_tiles_reset();
    tile_height = height;
}

int screen_colours_get_tile_height(void) {
    return tile_height;
}

void screen_colours_tile(int x, int y, int w, int h, int64_t fg, int64_t bg) {
    if (!tiles) tiles = calloc(TILE_COLUMNS * TILE_ROWS, sizeof(Tile));
    if (!tiles) return;
    for (int row = y; row < y + h && row < TILE_ROWS; row++) {
        for (int column = x; column < x + w && column < TILE_COLUMNS; column++) {
            Tile *tile = &tiles[row * TILE_COLUMNS + column];
            if (fg >= 0) {
                tile->fg = (uint32_t) fg | 0xFF000000;
                tile->has |= TILE_HAS_FG;
            }
            if (bg >= 0) {
                tile->bg = (uint32_t) bg | 0xFF000000;
                tile->has |= TILE_HAS_BG;
            }
        }
    }
    tiling = true;
}

MmGraphicsColour screen_colours_on_tile(int x, int y, MmGraphicsColour colour) {
    if (!tiling || colour < 0 || x / TILE_WIDTH >= TILE_COLUMNS || y / tile_height >= TILE_ROWS) return colour;
    const Tile *tile = &tiles[(y / tile_height) * TILE_COLUMNS + x / TILE_WIDTH];
    if (colour & 0xFFFFFF) return tile->has & TILE_HAS_FG ? (MmGraphicsColour) tile->fg : colour;
    return tile->has & TILE_HAS_BG ? (MmGraphicsColour) tile->bg : colour;
}

const uint32_t *screen_colours_apply(const uint32_t *pixels, int width, int height) {
    if (!mapping && !tiling) return pixels;
    const size_t size = (size_t) width * height;
    if (size > shown_size) {
        uint32_t *bigger = realloc(shown, size * sizeof(uint32_t));
        if (!bigger) return pixels;
        shown = bigger;
        shown_size = size;
    }
    for (int y = 0; y < height; y++) {
        const uint32_t *s = pixels + (size_t) y * width;
        uint32_t *d = shown + (size_t) y * width;
        const Tile *row = tiling && y / tile_height < TILE_ROWS
                ? &tiles[(y / tile_height) * TILE_COLUMNS] : NULL;
        for (int x = 0; x < width; x++) {
            uint32_t c = s[x];
            if (row && x / TILE_WIDTH < TILE_COLUMNS) {
                const Tile *tile = &row[x / TILE_WIDTH];
                if (c & 0xFFFFFF) {
                    if (tile->has & TILE_HAS_FG) c = tile->fg;
                } else if (tile->has & TILE_HAS_BG) {
                    c = tile->bg;
                }
            }
            if (mapping) {
                const int n = number_of(palette_kind, c);
                if (active_mapped[n]) c = active[n];
            }
            d[x] = c;
        }
    }
    return shown;
}
