/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_tilemap.c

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

// TILEMAP and TILEMAP( of version 8, after Peter Mather's graphics/TileMap.c: maps of
// tiles cut from an image of FLASH LOAD IMAGE, and sprites of one tile each.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../common/cstring.h"
#include "../common/flash.h"
#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/parse.h"
#include "../common/path.h"
#include "../common/utility.h"
#include "../core/commandtbl.h"
#include "cmd_tilemap.h"

#define TILEMAP_MAX  4
#define TILEMAP_MAX_SPRITES  64

typedef struct {
    uint16_t *map;      // cols * rows tile numbers, NULL if there is no map
    uint16_t *attrs;    // by tile number
    int num_attrs;
    unsigned slot;      // of the image with the tiles, 0 based
    int tile_w, tile_h;
    int tiles_per_row;
    int cols, rows;
    int view_x, view_y;
} Tilemap;

typedef struct {
    int16_t x, y;
    uint16_t tile;      // 1 based
    uint8_t map;
    bool active;
} TileSprite;

static Tilemap tilemaps[TILEMAP_MAX];
static TileSprite sprites[TILEMAP_MAX_SPRITES];

static void tilemap_release(Tilemap *tm) {
    free(tm->map);
    free(tm->attrs);
    memset(tm, 0, sizeof(*tm));
}

void tilemap_reset(void) {
    for (int i = 0; i < TILEMAP_MAX; i++) tilemap_release(&tilemaps[i]);
    memset(sprites, 0, sizeof(sprites));
}

/** The map of an argument, which must have been made. */
static Tilemap *get_map(const char *p) {
    const int id = getint(p, 1, TILEMAP_MAX);
    Tilemap *tm = &tilemaps[id - 1];
    if (!tm->map) error_throw_ex(kError, "Tilemap % not created", id);
    return tm;
}

/** Again after the last argument: a FUNCTION in one can have destroyed it. */
static void need_map(const Tilemap *tm) {
    if (!tm->map) error_throw_ex(kError, "Tilemap % not created", (int) (tm - tilemaps) + 1);
}

/** The sprite of an argument, which must have been made. */
static TileSprite *get_sprite(const char *p) {
    const int id = getint(p, 1, TILEMAP_MAX_SPRITES);
    if (!sprites[id - 1].active) error_throw_ex(kError, "Sprite % not created", id);
    return &sprites[id - 1];
}

/** The destination: N, F, L, T or 2; on a CMM2 the page of that letter, or a page number. */
static MmSurface *get_destination(const char *p) {
    MmSurfaceId id = -1;
    if (mmb_features.has_cmd_framebuffer && !mmb_features.has_cmd_page) {
        ON_FAILURE_ERROR_EX(parse_write_page(p, &id), NULL);
    } else {
        static const char *const letters[] = { "N", "L", "F", "2", "T" };
        for (int i = 0; i < 5 && id == -1; i++) {
            const char *q = checkstring(p, letters[i]);
            if (q && parse_is_end(q)) id = graphics_page_surface(i);
        }
        if (id == -1 && mmb_features.has_cmd_framebuffer) {
            id = graphics_page_surface(getint(p, 0, graphics_page_count() - 1));
        }
        if (id == -1) id = getint(p, 0, GRAPHICS_MAX_ID);
        if (!graphics_surface_exists(id)) ON_FAILURE_ERROR_EX(kGraphicsInvalidWriteSurface, NULL);
    }
    return &graphics_surfaces[id];
}

typedef struct {
    int width, height;
    const uint8_t *pixels;
} Tileset;

static Tileset get_tileset(unsigned slot) {
    Tileset set = { 0 };
    if (FAILED(flash_get_image(slot, &set.width, &set.height, &set.pixels))) {
        error_throw_ex(kError, "No image in slot %", (int) slot + 1);
    }
    return set;
}

/** Draws one tile; what of it is beyond the image is left out. */
static void draw_tile(MmSurface *dst, const Tileset *set, const Tilemap *tm, int tile,
                      int x, int y, int transparent) {
    const int src_x = (tile - 1) % tm->tiles_per_row * tm->tile_w;
    const int64_t src_y = (int64_t) ((tile - 1) / tm->tiles_per_row) * tm->tile_h;
    const int w = min(tm->tile_w, set->width - src_x);
    const int h = (int) min((int64_t) tm->tile_h, set->height - src_y);
    if (w < 1 || h < 1) return;
    ON_FAILURE_ERROR(graphics_draw_rgb121(dst, set->pixels, (set->width + 1) / 2, src_x,
                                          (int) src_y, x, y, w, h, transparent));
}

/**
 * The numbers of the DATA statements from a label on, in temporary memory. The position
 * of READ is left as it is.
 */
static uint16_t *read_data(const char *label, int count) {
    const char *p = findlabel(label);
    uint16_t *values = (uint16_t *) GetTempMemory((size_t) count * sizeof(uint16_t));
    int n = 0;
    while (n < count) {
        for (;;) {
            if (*p == 0) p++;
            if (*p == 0) {
                error_throw_ex(kError, "Not enough DATA for tilemap (need %, found %)", count, n);
            }
            if (*p == T_NEWLINE) p++;
            if (*p == T_LINENBR) p += 3;
            skipspace(p);
            if (*p == T_LABEL) {
                p += p[1] + 2;
                skipspace(p);
            }
            if (commandtbl_decode(p) == cmdDATA) break;
            while (*p) p++;
        }
        p += sizeof(CommandToken);
        skipspace(p);
        {
            getargs(&p, (MAX_ARG_COUNT * 2) - 1, DELIM_COMMA);
            for (int i = 0; i < argc && n < count; i += 2) {
                values[n++] = (uint16_t) getinteger(argv[i]);
            }
        }
        while (*p) p++;
    }
    return values;
}

static uint16_t *copy_values(const uint16_t *values, int count) {
    uint16_t *copy = (uint16_t *) malloc((size_t) count * sizeof(uint16_t));
    if (!copy) ON_FAILURE_ERROR_EX(kOutOfMemory, NULL);
    memcpy(copy, values, (size_t) count * sizeof(uint16_t));
    return copy;
}

static void install(Tilemap *tm, unsigned slot, int tw, int th, int tpr, int cols, int rows,
                    uint16_t *map) {
    tilemap_release(tm);
    tm->map = map;
    tm->slot = slot;
    tm->tile_w = tw;
    tm->tile_h = th;
    tm->tiles_per_row = tpr;
    tm->cols = cols;
    tm->rows = rows;
}

/** Splits "label, ..." and leaves p behind the comma. */
static const char *get_label(const char **p) {
    const char *q = *p;
    skipspace(q);
    if (!isnamestart(*q)) error_throw_ex(kError, "Expected label");
    const char *label = q;
    while (isnamechar(*q)) q++;
    skipspace(q);
    if (*q != ',') ERROR_SYNTAX;
    *p = q + 1;
    return label;
}

/** TILEMAP CREATE label, id, slot, tilew, tileh, tilesperrow, cols, rows */
static void cmd_tilemap_create(const char *p) {
    const char *label = get_label(&p);
    getargs(&p, 13, DELIM_COMMA);
    if (argc != 13) ERROR_SYNTAX;
    const int id = getint(argv[0], 1, TILEMAP_MAX) - 1;
    const unsigned slot = getint(argv[2], 1, FLASH_NUM_IMAGE_SLOTS) - 1;
    const int tw = getint(argv[4], 1, 256);
    const int th = getint(argv[6], 1, 256);
    const int tpr = getint(argv[8], 1, 1024);
    const int cols = getint(argv[10], 1, 10000);
    const int rows = getint(argv[12], 1, 10000);
    (void) get_tileset(slot);
    const uint16_t *values = read_data(label, cols * rows);
    install(&tilemaps[id], slot, tw, th, tpr, cols, rows, copy_values(values, cols * rows));
}

/**
 * The next number of a map file. Numbers are separated by commas, spaces or line ends,
 * and ' or # starts a comment. Returns 1 with a number, 0 at the end, -1 on any other
 * character and -2 on a number above 65535.
 */
static int file_value(FILE *f, int *value) {
    int c, v = -1;
    for (;;) {
        c = fgetc(f);
        if (c >= '0' && c <= '9') {
            v = (v < 0 ? 0 : v * 10) + (c - '0');
            if (v > 65535) return -2;
            continue;
        }
        const bool comment = c == '\'' || c == '#';
        if (comment) {
            while (c != EOF && c != '\n') c = fgetc(f);
        } else if (c != EOF && !strchr(" ,\t\r\n\x1a", c)) {
            return -1;
        }
        if (v >= 0) break;
        if (c == EOF) return 0;
    }
    *value = v;
    return 1;
}

/** TILEMAP LOAD file$, id, slot, tilew, tileh, tilesperrow: the width and height come first. */
static void cmd_tilemap_load(const char *p) {
    getargs(&p, 11, DELIM_COMMA);
    if (argc != 11) ERROR_SYNTAX;
    char filename[STRINGSIZE];
    ON_FAILURE_ERROR(parse_filename(argv[0], filename, sizeof(filename)));
    const int id = getint(argv[2], 1, TILEMAP_MAX) - 1;
    const unsigned slot = getint(argv[4], 1, FLASH_NUM_IMAGE_SLOTS) - 1;
    const int tw = getint(argv[6], 1, 256);
    const int th = getint(argv[8], 1, 256);
    const int tpr = getint(argv[10], 1, 1024);
    (void) get_tileset(slot);

    const char *name = strrchr(filename, '/');
    if (!strchr(name ? name : filename, '.')) {
        ON_FAILURE_ERROR(cstring_cat(filename, ".map", sizeof(filename)));
    }
    if (!path_exists(filename)) ON_FAILURE_ERROR(kFileNotFound);
    FILE *f = fopen(filename, "rb");
    if (!f) ON_FAILURE_ERROR(kFileNotFound);

    int cols = 0, rows = 0;
    int r = file_value(f, &cols);
    if (r == 1) r = file_value(f, &rows);
    if (r != 1 || cols < 1 || cols > 10000 || rows < 1 || rows > 10000) {
        fclose(f);
        if (r == -1) error_throw_ex(kError, "Invalid character in tilemap file");
        error_throw_ex(kError, "Tilemap file must start with width and height (1-10000)");
    }

    const int count = cols * rows;
    uint16_t *map = (uint16_t *) malloc((size_t) count * sizeof(uint16_t));
    if (!map) {
        fclose(f);
        ON_FAILURE_ERROR(kOutOfMemory);
    }
    int n = 0, v = 0;
    while (n < count && (r = file_value(f, &v)) == 1) map[n++] = (uint16_t) v;
    fclose(f);
    if (n < count) {
        free(map);
        if (r == -1) error_throw_ex(kError, "Invalid character in tilemap file");
        if (r == -2) error_throw_ex(kError, "Value out of range in tilemap file");
        error_throw_ex(kError, "Not enough data in tilemap file (need %, found %)", count, n);
    }
    install(&tilemaps[id], slot, tw, th, tpr, cols, rows, map);
}

/** TILEMAP ATTR label, id, numtiles */
static void cmd_tilemap_attr(const char *p) {
    const char *label = get_label(&p);
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) ERROR_SYNTAX;
    Tilemap *tm = get_map(argv[0]);
    const int count = getint(argv[2], 1, 65535);
    const uint16_t *values = read_data(label, count);
    uint16_t *attrs = copy_values(values, count);
    free(tm->attrs);
    tm->attrs = attrs;
    tm->num_attrs = count;
}

static void cmd_tilemap_destroy(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) ERROR_SYNTAX;
    tilemap_release(&tilemaps[getint(argv[0], 1, TILEMAP_MAX) - 1]);
}

/** TILEMAP SET id, col, row, tile */
static void cmd_tilemap_set(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 7) ERROR_SYNTAX;
    Tilemap *tm = get_map(argv[0]);
    const int col = getint(argv[2], 0, tm->cols - 1);
    const int row = getint(argv[4], 0, tm->rows - 1);
    const int tile = getint(argv[6], 0, 65535);
    need_map(tm);
    int_check(col, 0, tm->cols - 1);
    int_check(row, 0, tm->rows - 1);
    tm->map[col + row * tm->cols] = (uint16_t) tile;
}

/** TILEMAP DRAW id, dest, viewx, viewy, x, y, w, h [, transparent] */
static void cmd_tilemap_draw(const char *p) {
    getargs(&p, 17, DELIM_COMMA);
    if (argc != 15 && argc != 17) ERROR_SYNTAX;
    Tilemap *tm = get_map(argv[0]);
    MmSurface *dst = get_destination(argv[2]);
    const int vx = getint(argv[4], INT32_MIN / 2, INT32_MAX / 2);
    const int vy = getint(argv[6], INT32_MIN / 2, INT32_MAX / 2);
    const int sx = getint(argv[8], INT32_MIN / 2, INT32_MAX / 2);
    const int sy = getint(argv[10], INT32_MIN / 2, INT32_MAX / 2);
    const int vw = getint(argv[12], 1, 3840);
    const int vh = getint(argv[14], 1, 2160);
    const int transparent = argc == 17 ? getint(argv[16], -1, 15) : -1;
    need_map(tm);
    if (dst->type == kGraphicsNone) ON_FAILURE_ERROR(kGraphicsInvalidWriteSurface);
    const Tileset set = get_tileset(tm->slot);
    tm->view_x = vx;
    tm->view_y = vy;

    // The tiles the view touches, all of each, as far as the map goes.
    const int tw = tm->tile_w, th = tm->tile_h;
    const int col_start = vx / tw, row_start = vy / th;
    const int col_end = min((vx + vw - 1) / tw, tm->cols - 1);
    const int row_end = min((vy + vh - 1) / th, tm->rows - 1);
    for (int r = max(row_start, 0); r <= row_end; r++) {
        for (int c = max(col_start, 0); c <= col_end; c++) {
            const int tile = tm->map[c + r * tm->cols];
            if (tile == 0) continue;
            draw_tile(dst, &set, tm, tile, sx + (c - col_start) * tw - vx % tw,
                      sy + (r - row_start) * th - vy % th, transparent);
        }
    }
}

/** TILEMAP SCROLL id, dx, dy: moves the view, kept on the map. */
static void cmd_tilemap_scroll(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) ERROR_SYNTAX;
    Tilemap *tm = get_map(argv[0]);
    const int dx = getint(argv[2], INT32_MIN / 2, INT32_MAX / 2);
    const int dy = getint(argv[4], INT32_MIN / 2, INT32_MAX / 2);
    need_map(tm);
    const int64_t x = (int64_t) tm->view_x + dx, y = (int64_t) tm->view_y + dy;
    if (!graphics_current) ON_FAILURE_ERROR(kGraphicsInvalidWriteSurface);
    const int64_t max_x = (int64_t) tm->cols * tm->tile_w - graphics_current->width;
    const int64_t max_y = (int64_t) tm->rows * tm->tile_h - graphics_current->height;
    tm->view_x = (int) max(x, 0);
    tm->view_y = (int) max(y, 0);
    if (max_x > 0 && tm->view_x > max_x) tm->view_x = (int) max_x;
    if (max_y > 0 && tm->view_y > max_y) tm->view_y = (int) max_y;
}

/** TILEMAP VIEW id, x, y */
static void cmd_tilemap_view(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) ERROR_SYNTAX;
    Tilemap *tm = get_map(argv[0]);
    const int x = getint(argv[2], INT32_MIN / 2, INT32_MAX / 2);
    const int y = getint(argv[4], INT32_MIN / 2, INT32_MAX / 2);
    need_map(tm);
    tm->view_x = x;
    tm->view_y = y;
}

/** TILEMAP SPRITE CREATE id, map, tile, x, y */
static void cmd_sprite_create(const char *p) {
    getargs(&p, 9, DELIM_COMMA);
    if (argc != 9) ERROR_SYNTAX;
    TileSprite *sp = &sprites[getint(argv[0], 1, TILEMAP_MAX_SPRITES) - 1];
    const Tilemap *tm = get_map(argv[2]);
    const int tile = getint(argv[4], 1, 65535);
    const MMINTEGER x = getinteger(argv[6]), y = getinteger(argv[8]);
    sp->map = (uint8_t) (tm - tilemaps);
    sp->tile = (uint16_t) tile;
    sp->x = (int16_t) x;
    sp->y = (int16_t) y;
    sp->active = true;
}

/** TILEMAP SPRITE MOVE id, x, y */
static void cmd_sprite_move(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) ERROR_SYNTAX;
    TileSprite *sp = get_sprite(argv[0]);
    const MMINTEGER x = getinteger(argv[2]), y = getinteger(argv[4]);
    sp->x = (int16_t) x;
    sp->y = (int16_t) y;
}

/** TILEMAP SPRITE SET id, tile */
static void cmd_sprite_set(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) ERROR_SYNTAX;
    TileSprite *sp = get_sprite(argv[0]);
    sp->tile = (uint16_t) getint(argv[2], 1, 65535);
}

/** TILEMAP SPRITE DRAW dest, transparent */
static void cmd_sprite_draw(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) ERROR_SYNTAX;
    MmSurface *dst = get_destination(argv[0]);
    const int transparent = getint(argv[2], -1, 15);
    for (int i = 0; i < TILEMAP_MAX_SPRITES; i++) {
        const TileSprite *sp = &sprites[i];
        if (!sp->active || !tilemaps[sp->map].map) continue;
        const Tilemap *tm = &tilemaps[sp->map];
        const Tileset set = get_tileset(tm->slot);
        draw_tile(dst, &set, tm, sp->tile, sp->x, sp->y, transparent);
    }
}

static void cmd_tilemap_sprite(const char *p) {
    const char *q;
    if ((q = checkstring(p, "CREATE"))) {
        cmd_sprite_create(q);
    } else if ((q = checkstring(p, "MOVE"))) {
        cmd_sprite_move(q);
    } else if ((q = checkstring(p, "SET"))) {
        cmd_sprite_set(q);
    } else if ((q = checkstring(p, "DRAW"))) {
        cmd_sprite_draw(q);
    } else if ((q = checkstring(p, "DESTROY"))) {
        getargs(&q, 1, DELIM_COMMA);
        if (argc != 1) ERROR_SYNTAX;
        memset(&sprites[getint(argv[0], 1, TILEMAP_MAX_SPRITES) - 1], 0, sizeof(TileSprite));
    } else if (checkstring(p, "CLOSE")) {
        memset(sprites, 0, sizeof(sprites));
    } else {
        ERROR_SYNTAX;
    }
}

void cmd_tilemap(void) {
    const char *p;
    if ((p = checkstring(cmdline, "CREATE"))) {
        cmd_tilemap_create(p);
    } else if ((p = checkstring(cmdline, "LOAD"))) {
        cmd_tilemap_load(p);
    } else if ((p = checkstring(cmdline, "ATTR"))) {
        cmd_tilemap_attr(p);
    } else if ((p = checkstring(cmdline, "DESTROY"))) {
        cmd_tilemap_destroy(p);
    } else if ((p = checkstring(cmdline, "SET"))) {
        cmd_tilemap_set(p);
    } else if ((p = checkstring(cmdline, "DRAW"))) {
        cmd_tilemap_draw(p);
    } else if ((p = checkstring(cmdline, "SCROLL"))) {
        cmd_tilemap_scroll(p);
    } else if ((p = checkstring(cmdline, "VIEW"))) {
        cmd_tilemap_view(p);
    } else if (checkstring(cmdline, "CLOSE")) {
        tilemap_reset();
    } else if ((p = checkstring(cmdline, "SPRITE"))) {
        cmd_tilemap_sprite(p);
    } else {
        ERROR_SYNTAX;
    }
}

/** TILEMAP(SPRITE X|Y|TILE|W|H id) and TILEMAP(SPRITE HIT id1, id2) */
static void fun_tilemap_sprite(const char *p) {
    const char *q;
    if ((q = checkstring(p, "HIT"))) {
        getargs(&q, 3, DELIM_COMMA);
        if (argc != 3) ERROR_SYNTAX;
        const TileSprite *a = get_sprite(argv[0]), *b = get_sprite(argv[2]);
        const Tilemap *ta = &tilemaps[a->map], *tb = &tilemaps[b->map];
        iret = a->x < b->x + tb->tile_w && a->x + ta->tile_w > b->x
                && a->y < b->y + tb->tile_h && a->y + ta->tile_h > b->y;
        return;
    }
    static const char *const what[] = { "X", "Y", "TILE", "W", "H" };
    for (int i = 0; i < 5; i++) {
        if (!(q = checkstring(p, what[i]))) continue;
        getargs(&q, 1, DELIM_COMMA);
        if (argc != 1) ERROR_SYNTAX;
        const TileSprite *sp = get_sprite(argv[0]);
        switch (i) {
            case 0:  iret = sp->x; break;
            case 1:  iret = sp->y; break;
            case 2:  iret = sp->tile; break;
            case 3:  iret = tilemaps[sp->map].tile_w; break;
            default: iret = tilemaps[sp->map].tile_h; break;
        }
        return;
    }
    ERROR_SYNTAX;
}

void fun_tilemap(void) {
    const char *p;
    if ((p = checkstring(ep, "TILE"))) {
        // The tile at a pixel of the map.
        getargs(&p, 5, DELIM_COMMA);
        if (argc != 5) ERROR_SYNTAX;
        const Tilemap *tm = get_map(argv[0]);
        const MMINTEGER x = getinteger(argv[2]), y = getinteger(argv[4]);
        need_map(tm);
        const MMINTEGER col = x / tm->tile_w, row = y / tm->tile_h;
        iret = col < 0 || col >= tm->cols || row < 0 || row >= tm->rows
                ? 0 : tm->map[col + row * tm->cols];
    } else if ((p = checkstring(ep, "COLLISION"))) {
        // The first tile in a box, with a mask only one with an attribute of it.
        getargs(&p, 11, DELIM_COMMA);
        if (argc != 9 && argc != 11) ERROR_SYNTAX;
        const Tilemap *tm = get_map(argv[0]);
        const int x = getint(argv[2], INT32_MIN / 2, INT32_MAX / 2);
        const int y = getint(argv[4], INT32_MIN / 2, INT32_MAX / 2);
        const int w = getint(argv[6], INT32_MIN / 2, INT32_MAX / 2);
        const int h = getint(argv[8], INT32_MIN / 2, INT32_MAX / 2);
        const MMINTEGER mask = argc == 11 ? getinteger(argv[10]) : 0;
        need_map(tm);
        const int col_end = min((x + w - 1) / tm->tile_w, tm->cols - 1);
        const int row_end = min((y + h - 1) / tm->tile_h, tm->rows - 1);
        iret = 0;
        for (int r = max(y / tm->tile_h, 0); r <= row_end && iret == 0; r++) {
            for (int c = max(x / tm->tile_w, 0); c <= col_end && iret == 0; c++) {
                const int tile = tm->map[c + r * tm->cols];
                if (tile == 0) continue;
                if (mask == 0 || (tile <= tm->num_attrs && (tm->attrs[tile - 1] & mask))) {
                    iret = tile;
                }
            }
        }
    } else if ((p = checkstring(ep, "ATTR"))) {
        getargs(&p, 3, DELIM_COMMA);
        if (argc != 3) ERROR_SYNTAX;
        const Tilemap *tm = get_map(argv[0]);
        const int tile = getint(argv[2], 1, 65535);
        iret = tile <= tm->num_attrs ? tm->attrs[tile - 1] : 0;
    } else if ((p = checkstring(ep, "VIEWX"))) {
        iret = get_map(p)->view_x;
    } else if ((p = checkstring(ep, "VIEWY"))) {
        iret = get_map(p)->view_y;
    } else if ((p = checkstring(ep, "COLS"))) {
        iret = get_map(p)->cols;
    } else if ((p = checkstring(ep, "ROWS"))) {
        iret = get_map(p)->rows;
    } else if ((p = checkstring(ep, "SPRITE"))) {
        fun_tilemap_sprite(p);
    } else {
        ERROR_SYNTAX;
    }
    targ = T_INT;  // the arguments have set it to their own
}
