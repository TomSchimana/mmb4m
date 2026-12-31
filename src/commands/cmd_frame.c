/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_frame.c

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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../common/codepage.h"
#include "../common/console.h"
#include "../common/error.h"
#include "../common/graphics.h"
#include "../common/fonttbl.h"
#include "../common/keybuf.h"
#include "../common/mmb4l.h"
#include "../common/mmtime.h"
#include "../common/parse.h"
#include "../common/utility.h"
#include "../core/thread.h"
#include "../core/tokentbl.h"
#include "cmd_frame.h"

// FRAME as version 8 of the PicoMite has it: a buffer of character cells, the
// panels and overlays drawn in it, and FRAME WRITE, which puts what changed on
// the screen: the terminal, and the surface that is being drawn on if there is
// one.

#define FRAME_MAX_SIDE      512
#define FRAME_MAX_IDS       1024          // panel numbers
#define FRAME_MAX_VSIDE     10000
#define FRAME_MAX_VCELLS    (1 << 22)
#define FRAME_BLINK_NS      500000000LL
#define CELL(ch, fc, bc)    ((uint16_t) ((uint8_t) (ch) | ((fc) << 8) | ((bc) << 12)))
#define UNDRAWN             0xFFFF

// Box drawing characters of CP437: single, double and the two mixed junctions.
typedef struct {
    uint8_t top_left, top_right, bottom_left, bottom_right, horizontal, vertical,
            cross, tee_up, tee_down, tee_left, tee_right;
} BoxChars;

static const BoxChars SINGLE = { 218, 191, 192, 217, 196, 179, 197, 193, 194, 195, 180 };
static const BoxChars DUAL   = { 201, 187, 200, 188, 205, 186, 206, 202, 203, 204, 185 };
#define SINGLE_DOUBLE_LEFT   198  // single vertical, double horizontal
#define SINGLE_DOUBLE_RIGHT  181
#define DOUBLE_SINGLE_LEFT   199  // double vertical, single horizontal
#define DOUBLE_SINGLE_RIGHT  182

// The nearest ANSI colour for each of the 16 RGB121 colours.
static const uint8_t ANSI_OF_RGB121[16] = {
    30, 34, 32, 36, 32, 94, 92, 96, 31, 35, 33, 95, 93, 95, 93, 97
};

typedef struct {
    uint16_t *cells;
    int w, h;
} Cells;

typedef struct {
    bool active;
    int x1, y1, x2, y2;           // interior, in the frame or in the overlay
    int cx, cy;                   // cursor, within the interior or the virtual buffer
    uint8_t fc, bc;
    Cells virt;                   // FRAME VBUF, or nothing
    int sx, sy;                   // FRAME SCROLL
} Panel;

typedef struct {
    int id;
    Cells cells;
    int ox, oy;
    bool visible;
    int zorder;
} Overlay;

static struct {
    Cells main;                   // what is composed
    Cells shown;                  // what is on the screen
    Panel *panels;
    int num_panels;               // highest panel number in use
    Overlay *overlays;
    int num_overlays;
    int zcounter;
    bool cursor_on;
    int last_panel;
    bool cursor_hidden;           // of the terminal
    bool inverted;                // the cursor drawn on the surface
    int inverted_x, inverted_y;
    bool blink_on;
    int64_t blink_time;
} frame;

static void frame_free_panels(void) {
    for (int i = 0; i < frame.num_panels; i++) free(frame.panels[i].virt.cells);
    for (int i = 0; i < frame.num_overlays; i++) free(frame.overlays[i].cells.cells);
    free(frame.panels);
    free(frame.overlays);
    frame.panels = NULL;
    frame.overlays = NULL;
    frame.num_panels = frame.num_overlays = frame.zcounter = frame.last_panel = 0;
}

void frame_reset(void) {
    if (!frame.main.cells) return;
    frame_free_panels();
    free(frame.main.cells);
    free(frame.shown.cells);
    if (frame.cursor_hidden) {
        printf("\033[?25h");
        fflush(stdout);
    }
    memset(&frame, 0, sizeof(frame));
}

static void *frame_alloc(size_t count, size_t size) {
    void *p = calloc(count, size);
    if (!p) error_throw(kOutOfMemory);
    return p;
}

static inline void put_cell(Cells *c, int x, int y, uint16_t cell) {
    if (x >= 0 && x < c->w && y >= 0 && y < c->h) c->cells[y * c->w + x] = cell;
}

static inline uint16_t get_cell(const Cells *c, int x, int y) {
    return (x >= 0 && x < c->w && y >= 0 && y < c->h) ? c->cells[y * c->w + x] : 0;
}

static void fill_cells(Cells *c, int x1, int y1, int x2, int y2, uint16_t cell) {
    for (int y = max(y1, 0); y <= min(y2, c->h - 1); y++) {
        for (int x = max(x1, 0); x <= min(x2, c->w - 1); x++) c->cells[y * c->w + x] = cell;
    }
}

static Overlay *find_overlay(int id) {
    for (int i = 0; i < frame.num_overlays; i++) {
        if (frame.overlays[i].id == id) return &frame.overlays[i];
    }
    return NULL;
}

/** The buffer that holds the border of a panel. */
static Cells *border_cells(int id) {
    Overlay *ov = find_overlay(id);
    return ov ? &ov->cells : &frame.main;
}

/** Where the text of a panel goes, and the area of it there. */
static Cells *text_cells(int id, int *ox, int *oy, int *pw, int *ph) {
    Panel *p = &frame.panels[id - 1];
    if (p->virt.cells) {
        *ox = *oy = 0;
        *pw = p->virt.w;
        *ph = p->virt.h;
        return &p->virt;
    }
    *ox = p->x1;
    *oy = p->y1;
    *pw = p->x2 - p->x1 + 1;
    *ph = p->y2 - p->y1 + 1;
    return border_cells(id);
}

/** Grows the panel table so that there is a panel 'id'. */
static void need_panel(int id) {
    if (!frame.main.cells) error_throw_ex(kError, "Frame not created");  // closed by an argument
    if (id <= frame.num_panels) return;
    Panel *p = realloc(frame.panels, id * sizeof(Panel));
    if (!p) error_throw(kOutOfMemory);
    memset(p + frame.num_panels, 0, (id - frame.num_panels) * sizeof(Panel));
    frame.panels = p;
    frame.num_panels = id;
}

/**
 * An active panel. The table moves when a panel is added and goes with FRAME CLEAR, and a FUNCTION
 * in an argument can do either: asked for by its number after the last argument.
 */
static Panel *panel_of(int id) {
    if (id > frame.num_panels || !frame.panels[id - 1].active) {
        error_throw_ex(kError, "Panel % not active", id);
    }
    return &frame.panels[id - 1];
}

/** The number of an argument's panel, which is active. */
static int get_panel_id(const char *arg) {
    const MMINTEGER id = getinteger(arg);
    int_check(id, 1, frame.num_panels);
    (void) panel_of((int) id);
    return (int) id;
}

static Panel *get_panel(const char *arg) {
    return panel_of(get_panel_id(arg));
}

static void set_panel(Panel *p, int x1, int y1, int x2, int y2, uint8_t fc) {
    free(p->virt.cells);
    memset(p, 0, sizeof(*p));
    p->active = true;
    p->x1 = x1;
    p->y1 = y1;
    p->x2 = x2;
    p->y2 = y2;
    p->fc = fc;
}

static uint8_t to_rgb121(MmGraphicsColour c) {
    return ((c & 0x800000) >> 20) | ((c & 0x00C000) >> 13) | ((c & 0x000080) >> 7);
}

static uint8_t get_colour(const char *arg) {
    return to_rgb121(graphics_get_colour(arg, RGB_BLACK));
}

static bool is_double_arg(const char *arg) {
    if (!checkstring(arg, "DOUBLE")) ERROR_SYNTAX;
    return true;
}

// ---------------------------------------------------------------------------
// The screen
// ---------------------------------------------------------------------------

static bool to_terminal(void) { return mmb_options.console & kSerial; }

/** Draws one cell on the surface that is being drawn on. */
static void surface_cell(int x, int y, uint16_t cell) {
    if (!graphics_current) return;
    int px = x * font_width(graphics_font);
    int py = y * font_height(graphics_font);
    char c = cell & 0xFF;
    if (c == 0) c = ' ';
    const bool y_up = graphics_y_up;
    graphics_y_up = false;
    const MmResult result = graphics_draw_char(graphics_current, &px, &py, graphics_font,
            GRAPHICS_RGB121_COLOURS[(cell >> 8) & 0xF], GRAPHICS_RGB121_COLOURS[cell >> 12],
            c, kOrientNormal);
    graphics_y_up = y_up;
    ON_FAILURE_ERROR(result);
}

/** A character of a cell as UTF-8: in the OPTION CODEPAGE, else in CP437. */
static void terminal_char(uint8_t c) {
    if (c < 32 || c == 127) {
        putchar(' ');
    } else if (c < 127) {
        putchar(c);
    } else {
        const char *page = mmb_options.codepage
                ? mmb_options.codepage
                : codepage_data_to_ordinal_map[kCodepageCP437].name;
        if (!page) {
            putchar(' ');
        } else {
            const char *utf8 = page + 4 * (c - 128);
            for (int i = 0; i < 4 && utf8[i]; i++) putchar(utf8[i]);
        }
    }
}

static void terminal_size(int *w, int *h) {
    if (FAILED(console_get_size(w, h)) || *w < 1 || *h < 1) {
        *w = 80;
        *h = 24;
    }
}

static void terminal_cursor(bool show) {
    printf(show ? "\033[?25h" : "\033[?25l");
    frame.cursor_hidden = !show;
}

/** Copies the visible part of each virtual buffer to its panel. */
static void flush_virtual(void) {
    for (int i = 0; i < frame.num_panels; i++) {
        Panel *p = &frame.panels[i];
        if (!p->active || !p->virt.cells) continue;
        Cells *dst = border_cells(i + 1);
        for (int y = 0; y <= p->y2 - p->y1; y++) {
            for (int x = 0; x <= p->x2 - p->x1; x++) {
                const int vx = p->sx + x, vy = p->sy + y;
                put_cell(dst, p->x1 + x, p->y1 + y,
                        (vx < p->virt.w && vy < p->virt.h)
                                ? get_cell(&p->virt, vx, vy) : CELL(' ', p->fc, p->bc));
            }
        }
    }
}

/** The cell at x, y with the overlays on top. */
static uint16_t composed_cell(int x, int y) {
    uint16_t cell = get_cell(&frame.main, x, y);
    int z = -1;
    for (int i = 0; i < frame.num_overlays; i++) {
        const Overlay *ov = &frame.overlays[i];
        if (ov->visible && ov->zorder > z && x >= ov->ox && x < ov->ox + ov->cells.w
                && y >= ov->oy && y < ov->oy + ov->cells.h) {
            z = ov->zorder;
            cell = get_cell(&ov->cells, x - ov->ox, y - ov->oy);
        }
    }
    return cell;
}

static void restore_inverted(void) {
    if (!frame.inverted) return;
    frame.inverted = false;
    surface_cell(frame.inverted_x, frame.inverted_y,
            get_cell(&frame.shown, frame.inverted_x, frame.inverted_y));
}

static void draw_inverted(int x, int y) {
    const uint16_t cell = get_cell(&frame.shown, x, y);
    if (!graphics_current || cell == UNDRAWN) return;
    int fg = (cell >> 8) & 0xF, bg = cell >> 12;
    if (fg == bg) fg = (bg == 0xF) ? 0 : 0xF;  // or it would not show
    surface_cell(x, y, CELL(cell & 0xFF, bg, fg));
    frame.inverted = true;
    frame.inverted_x = x;
    frame.inverted_y = y;
}

/** Puts what changed on the screen. */
static bool frame_render(void) {
    flush_virtual();
    restore_inverted();

    const bool term = to_terminal();
    int tw = 0, th = 0;
    if (term) terminal_size(&tw, &th);

    bool changed = false;
    int next_x = -1, next_y = -1, colour = -1;
    for (int y = 0; y < frame.main.h; y++) {
        for (int x = 0; x < frame.main.w; x++) {
            const uint16_t cell = composed_cell(x, y);
            if (cell == frame.shown.cells[y * frame.shown.w + x]) continue;
            frame.shown.cells[y * frame.shown.w + x] = cell;
            surface_cell(x, y, cell);
            if (term && x < tw && y < th) {
                if (!changed) {
                    console_flush();
                    printf("\0337");  // the cursor and the colours, to put back
                    terminal_cursor(false);
                    changed = true;
                }
                if (x != next_x || y != next_y) printf("\033[%d;%dH", y + 1, x + 1);
                next_x = x + 1;
                next_y = y;
                if ((cell >> 8) != colour) {
                    colour = cell >> 8;
                    printf("\033[0;%d;%dm", ANSI_OF_RGB121[cell >> 8 & 0xF],
                            ANSI_OF_RGB121[cell >> 12] + 10);
                }
                terminal_char(cell & 0xFF);
            }
        }
    }
    if (changed) {
        printf("\0338");
        fflush(stdout);
    }
    return changed;
}

/** Where the cursor of a panel is on the screen, false if it cannot be seen. */
static bool cursor_position(int id, int *x, int *y) {
    if (id < 1 || id > frame.num_panels || !frame.panels[id - 1].active) return false;
    const Panel *p = &frame.panels[id - 1];
    *x = p->x1 + p->cx - (p->virt.cells ? p->sx : 0);
    *y = p->y1 + p->cy - (p->virt.cells ? p->sy : 0);
    const Overlay *ov = find_overlay(id);
    if (ov) {
        if (!ov->visible) return false;
        *x += ov->ox;
        *y += ov->oy;
        for (int i = 0; i < frame.num_overlays; i++) {
            const Overlay *o = &frame.overlays[i];
            if (o->visible && o->zorder > ov->zorder && *x >= o->ox && *x < o->ox + o->cells.w
                    && *y >= o->oy && *y < o->oy + o->cells.h) return false;
        }
    }
    return *x >= 0 && *x < frame.main.w && *y >= 0 && *y < frame.main.h;
}

/** Shows the cursor at x, y of the screen and starts its blinking. */
static void show_cursor(int x, int y) {
    if (to_terminal()) {
        int tw, th;
        terminal_size(&tw, &th);
        if (x < tw && y < th) console_set_cursor_pos(x, y);
        if (frame.cursor_on) terminal_cursor(true);
        fflush(stdout);
    }
    if (frame.cursor_on) {
        restore_inverted();
        draw_inverted(x, y);
        frame.blink_on = true;
        frame.blink_time = mmtime_now_ns();
    }
}

static void blink_cursor(int x, int y) {
    if (!frame.cursor_on || mmtime_now_ns() - frame.blink_time < FRAME_BLINK_NS) return;
    frame.blink_time = mmtime_now_ns();
    frame.blink_on = !frame.blink_on;
    if (frame.blink_on) draw_inverted(x, y); else restore_inverted();
    if (to_terminal()) {
        terminal_cursor(frame.blink_on);
        fflush(stdout);
    }
}

// ---------------------------------------------------------------------------
// The commands
// ---------------------------------------------------------------------------

static void frame_create(void) {
    if (frame.main.cells) error_throw_ex(kError, "Frame already exists");
    int w, h;
    if (graphics_current) {
        w = graphics_current->width / font_width(graphics_font);
        h = graphics_current->height / font_height(graphics_font);
    } else {
        terminal_size(&w, &h);
    }
    w = min(max(w, 1), FRAME_MAX_SIDE);
    h = min(max(h, 1), FRAME_MAX_SIDE);
    frame.main = (Cells) { frame_alloc(w * h, sizeof(uint16_t)), w, h };
    frame.shown = (Cells) { frame_alloc(w * h, sizeof(uint16_t)), w, h };
    memset(frame.shown.cells, 0xFF, w * h * sizeof(uint16_t));
    if (to_terminal()) console_clear();
    if (graphics_current) ON_FAILURE_ERROR(graphics_cls(graphics_current, graphics_bcolour));
}

/** FRAME BOX x, y, w, h [, cols, rows [, fc [, DOUBLE]]] */
static void frame_box(const char *p) {
    getargs(&p, 15, DELIM_COMMA);
    if (argc < 7) ERROR_ARGUMENT_COUNT;
    const int x = getint(argv[0], 0, frame.main.w - 1);
    const int y = getint(argv[2], 0, frame.main.h - 1);
    const int w = getint(argv[4], 2, frame.main.w - 1 - x);
    const int h = getint(argv[6], 2, frame.main.h - 1 - y);
    const int cols = has_arg(8) ? getint(argv[8], 1, frame.main.w) : 1;
    const int rows = has_arg(10) ? getint(argv[10], 1, frame.main.h) : 1;
    const uint8_t fc = has_arg(12) ? get_colour(argv[12]) : to_rgb121(graphics_fcolour);
    const BoxChars *b = has_arg(14) && is_double_arg(argv[14]) ? &DUAL : &SINGLE;
    if (w < 2 * cols) error_throw_ex(kError, "Box too narrow");
    if (h < 2 * rows) error_throw_ex(kError, "Box too short");
    if (frame.num_panels + cols * rows > FRAME_MAX_IDS) error_throw_ex(kError, "Too many panels");

    // Line i of the grid: what does not divide goes to the first columns and rows.
    #define COL(i) (x + (i) * ((w - cols) / cols + 1) + min((i), (w - cols) % cols))
    #define ROW(i) (y + (i) * ((h - rows) / rows + 1) + min((i), (h - rows) % rows))

    for (int r = 0; r <= rows; r++) {
        for (int c = 0; c <= cols; c++) {
            uint8_t ch;
            if (r == 0) ch = c == 0 ? b->top_left : c == cols ? b->top_right : b->tee_down;
            else if (r == rows) ch = c == 0 ? b->bottom_left : c == cols ? b->bottom_right : b->tee_up;
            else ch = c == 0 ? b->tee_left : c == cols ? b->tee_right : b->cross;
            put_cell(&frame.main, COL(c), ROW(r), CELL(ch, fc, 0));
            if (c < cols) {
                fill_cells(&frame.main, COL(c) + 1, ROW(r), COL(c + 1) - 1, ROW(r),
                        CELL(b->horizontal, fc, 0));
            }
            if (r < rows) {
                fill_cells(&frame.main, COL(c), ROW(r) + 1, COL(c), ROW(r + 1) - 1,
                        CELL(b->vertical, fc, 0));
            }
        }
    }

    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            const int id = frame.num_panels + 1;
            need_panel(id);
            set_panel(&frame.panels[id - 1], COL(c) + 1, ROW(r) + 1, COL(c + 1) - 1,
                    ROW(r + 1) - 1, to_rgb121(graphics_fcolour));
        }
    }
    #undef COL
    #undef ROW
}

/** FRAME TITLE panel, text$ [, colour] */
static void frame_title(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc < 3) ERROR_ARGUMENT_COUNT;
    const int id = get_panel_id(argv[0]);
    const uint8_t *text = (const uint8_t *) getCstring(argv[2]);
    const int colour = has_arg(4) ? get_colour(argv[4]) : -1;
    const Panel *panel = panel_of(id);
    const uint8_t fc = colour < 0 ? panel->fc : colour;
    const int pw = panel->x2 - panel->x1 + 1;
    const int len = max(0, min((int) strlen((const char *) text), pw - 2));
    const int start = panel->x1 + (pw - len) / 2;
    const int y = panel->y1 - 1;
    Cells *dst = border_cells(id);
    const bool dual = (get_cell(dst, panel->x1 - 1, y) & 0xFF) == DUAL.top_left;

    if (start - 1 >= panel->x1) {
        put_cell(dst, start - 1, y,
                CELL(dual ? SINGLE_DOUBLE_RIGHT : SINGLE.tee_right, fc, panel->bc));
    }
    for (int i = 0; i < len; i++) put_cell(dst, start + i, y, CELL(text[i], fc, panel->bc));
    if (start + len <= panel->x2) {
        put_cell(dst, start + len, y,
                CELL(dual ? SINGLE_DOUBLE_LEFT : SINGLE.tee_left, fc, panel->bc));
    }
}

/** FRAME HLINE panel, row [, colour [, DOUBLE]] */
static void frame_hline(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc < 3) ERROR_ARGUMENT_COUNT;
    const int id = get_panel_id(argv[0]);
    const MMINTEGER row = getinteger(argv[2]);
    int_check(row, 0, panel_of(id)->y2 - panel_of(id)->y1);
    const uint8_t fc = has_arg(4) ? get_colour(argv[4]) : to_rgb121(graphics_fcolour);
    const bool dual = has_arg(6) && is_double_arg(argv[6]);
    const Panel *panel = panel_of(id);
    const int y = panel->y1 + (int) row;
    Cells *dst = border_cells(id);
    const bool border_dual =
            (get_cell(dst, panel->x1 - 1, panel->y1 - 1) & 0xFF) == DUAL.top_left;

    const uint8_t left = border_dual
            ? (dual ? DUAL.tee_left : DOUBLE_SINGLE_LEFT)
            : (dual ? SINGLE_DOUBLE_LEFT : SINGLE.tee_left);
    const uint8_t right = border_dual
            ? (dual ? DUAL.tee_right : DOUBLE_SINGLE_RIGHT)
            : (dual ? SINGLE_DOUBLE_RIGHT : SINGLE.tee_right);
    put_cell(dst, panel->x1 - 1, y, CELL(left, fc, panel->bc));
    put_cell(dst, panel->x2 + 1, y, CELL(right, fc, panel->bc));
    fill_cells(dst, panel->x1, y, panel->x2, y,
            CELL(dual ? DUAL.horizontal : SINGLE.horizontal, fc, panel->bc));
}

/** Writes at the cursor of a panel, scrolling first if it is below the panel. */
static void panel_putc(int id, uint8_t c, uint8_t fc) {
    Panel *p = &frame.panels[id - 1];
    int ox, oy, pw, ph;
    Cells *dst = text_cells(id, &ox, &oy, &pw, &ph);
    if (p->cy >= ph) {
        for (int y = 1; y < ph; y++) {
            for (int x = 0; x < pw; x++) {
                put_cell(dst, ox + x, oy + y - 1, get_cell(dst, ox + x, oy + y));
            }
        }
        fill_cells(dst, ox, oy + ph - 1, ox + pw - 1, oy + ph - 1, CELL(' ', fc, p->bc));
        p->cy = ph - 1;
        p->cx = 0;
    }
    put_cell(dst, ox + p->cx, oy + p->cy, CELL(c, fc, p->bc));
    p->cx++;
}

/** FRAME PRINT panel, text$ [, fc [, WRAP]] */
static void frame_print(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc < 3) ERROR_ARGUMENT_COUNT;
    const int id = get_panel_id(argv[0]);
    const uint8_t *s = (const uint8_t *) getCstring(argv[2]);
    const int colour = has_arg(4) ? get_colour(argv[4]) : -1;
    bool wrap = false;
    if (has_arg(6)) {
        if (!checkstring(argv[6], "WRAP")) ERROR_SYNTAX;
        wrap = true;
    }
    Panel *panel = panel_of(id);
    const uint8_t fc = colour < 0 ? panel->fc : colour;
    frame.last_panel = id;

    int ox, oy, pw, ph;
    (void) text_cells(id, &ox, &oy, &pw, &ph);
    for (; *s; s++) {
        if (panel->cy >= ph && !wrap) break;
        if (*s == '\n') {
            panel->cx = 0;
            panel->cy++;
        } else if (*s == '\r') {
            panel->cx = 0;
        } else {
            if (panel->cx >= pw) {
                if (!wrap) continue;  // clipped
                panel->cx = 0;
                panel->cy++;
            }
            panel_putc(id, *s, fc);
        }
    }
}

/** FRAME INPUT panel, variable [, prompt$ [, fc]] */
static void frame_input(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc < 3) ERROR_ARGUMENT_COUNT;
    const int id = get_panel_id(argv[0]);
    const uint8_t *prompt = has_arg(4) ? (const uint8_t *) getCstring(argv[4]) : NULL;
    const int colour = has_arg(6) ? get_colour(argv[6]) : -1;

    void *var = findvar(argv[2], V_FIND);
    if (vartbl[VarIndex].type & T_CONST) error_throw_legacy("Cannot change a constant");
    const int type = vartbl[VarIndex].type;
    const int size = vartbl[VarIndex].size;
    Panel *panel = panel_of(id);
    const uint8_t fc = colour < 0 ? panel->fc : colour;

    int ox, oy, pw, ph;
    Cells *dst = text_cells(id, &ox, &oy, &pw, &ph);
    for (; prompt && *prompt; prompt++) {
        if (*prompt == '\n') {
            panel->cx = 0;
            panel->cy++;
        } else if (*prompt == '\r') {
            panel->cx = 0;
        } else {
            if (panel->cx >= pw) {
                panel->cx = 0;
                panel->cy++;
            }
            panel_putc(id, *prompt, fc);
        }
    }

    char buf[STRINGSIZE];
    int len = 0;
    for (;;) {
        (void) frame_render();
        int x = 0, y = 0;
        const bool seen = cursor_position(id, &x, &y);
        if (seen) {
            show_cursor(x, y);
            if (to_terminal()) {
                terminal_cursor(true);  // there is typing to follow
                fflush(stdout);
            }
        }

        int c;
        for (;;) {
            perform_background_tasks();
            if (seen) blink_cursor(x, y);
            c = keybuf_get();
            if (c != -1) break;
            if (keybuf_exhausted()) {
                c = '\n';
                break;
            }
            thread_poll(0);
            mmtime_sleep_ns(MICROSECONDS_TO_NANOSECONDS(1000));
        }
        restore_inverted();
        // Another thread may have added panels, which moves the table, or taken this one away.
        panel = panel_of(id);
        dst = text_cells(id, &ox, &oy, &pw, &ph);

        if (c == '\r' || c == '\n') {
            break;
        } else if (c == '\b' || c == 127) {
            if (len == 0) continue;
            len--;
            if (panel->cx > 0) {
                panel->cx--;
            } else if (panel->cy > 0) {
                panel->cy--;
                panel->cx = pw - 1;
            }
            put_cell(dst, ox + panel->cx, oy + panel->cy, CELL(' ', fc, panel->bc));
        } else if (c >= ' ' && c <= 126 && len < MAXSTRLEN) {
            buf[len++] = c;
            panel_putc(id, c, fc);
            if (panel->cx >= pw) {
                panel->cx = 0;
                panel->cy++;
            }
        }
    }
    buf[len] = '\0';

    panel->cx = 0;
    panel->cy++;
    (void) frame_render();
    int x, y;
    if (cursor_position(id, &x, &y)) show_cursor(x, y);

    if (type & T_STR) {
        if (len > size) error_throw_legacy("String too long");
        strcpy(var, buf);
        CtoM(var);
    } else if (type & T_INT) {
        *((MMINTEGER *) var) = strtoll(buf, NULL, 10);
    } else {
        *((MMFLOAT *) var) = (MMFLOAT) atof(buf);
    }
}

/** FRAME CLS [panel] */
static void frame_cls(const char *p) {
    if (!parse_is_end(p)) {
        const int id = get_panel_id(p);
        Panel *panel = panel_of(id);
        int ox, oy, pw, ph;
        Cells *dst = text_cells(id, &ox, &oy, &pw, &ph);
        fill_cells(dst, ox, oy, ox + pw - 1, oy + ph - 1, CELL(' ', panel->fc, panel->bc));
        panel->cx = panel->cy = 0;
        return;
    }
    memset(frame.main.cells, 0, frame.main.w * frame.main.h * sizeof(uint16_t));
    for (int i = 0; i < frame.num_panels; i++) {
        Panel *panel = &frame.panels[i];
        panel->cx = panel->cy = 0;
        if (panel->virt.cells) {
            fill_cells(&panel->virt, 0, 0, panel->virt.w - 1, panel->virt.h - 1,
                    CELL(' ', panel->fc, panel->bc));
        }
    }
}

/** FRAME CURSOR ON | OFF | panel, x, y */
static void frame_cursor(const char *p) {
    if (checkstring(p, "ON")) {
        frame.cursor_on = true;
    } else if (checkstring(p, "OFF")) {
        frame.cursor_on = false;
        restore_inverted();
        if (to_terminal()) {
            terminal_cursor(false);
            fflush(stdout);
        }
    } else {
        getargs(&p, 5, DELIM_COMMA);
        if (argc < 5) ERROR_ARGUMENT_COUNT;
        const int id = get_panel_id(argv[0]);
        int ox, oy, pw, ph;
        (void) text_cells(id, &ox, &oy, &pw, &ph);
        const int cx = getint(argv[2], 0, pw - 1);
        const int cy = getint(argv[4], 0, ph - 1);
        Panel *panel = panel_of(id);
        panel->cx = cx;
        panel->cy = cy;
    }
}

/** FRAME PANEL id, x, y, w, h */
static void frame_panel(const char *p) {
    getargs(&p, 9, DELIM_COMMA);
    if (argc < 9) ERROR_ARGUMENT_COUNT;
    const int id = getint(argv[0], 1, FRAME_MAX_IDS);
    const int x = getint(argv[2], 0, frame.main.w - 1);
    const int y = getint(argv[4], 0, frame.main.h - 1);
    const int w = getint(argv[6], 1, frame.main.w - x);
    const int h = getint(argv[8], 1, frame.main.h - y);
    if (find_overlay(id)) error_throw_ex(kError, "Panel ID already in use");
    need_panel(id);
    set_panel(&frame.panels[id - 1], x, y, x + w - 1, y + h - 1, to_rgb121(graphics_fcolour));
}

/** FRAME OVERLAY id, width, height [, colour [, DOUBLE]] */
static void frame_overlay(const char *p) {
    getargs(&p, 9, DELIM_COMMA);
    if (argc < 5) ERROR_ARGUMENT_COUNT;
    const int id = getint(argv[0], 1, FRAME_MAX_IDS);
    const int w = getint(argv[2], 3, frame.main.w);
    const int h = getint(argv[4], 3, frame.main.h);
    const uint8_t fc = has_arg(6) ? get_colour(argv[6]) : to_rgb121(graphics_fcolour);
    const BoxChars *b = has_arg(8) && is_double_arg(argv[8]) ? &DUAL : &SINGLE;
    if (id <= frame.num_panels && frame.panels[id - 1].active) {
        error_throw_ex(kError, "Panel ID already in use");
    }
    need_panel(id);

    Overlay *list = realloc(frame.overlays, (frame.num_overlays + 1) * sizeof(Overlay));
    if (!list) error_throw(kOutOfMemory);
    frame.overlays = list;
    Overlay *ov = &list[frame.num_overlays];
    *ov = (Overlay) { .id = id, .cells = { frame_alloc(w * h, sizeof(uint16_t)), w, h } };
    frame.num_overlays++;

    Cells *c = &ov->cells;
    fill_cells(c, 0, 0, w - 1, h - 1, ' ');  // opaque
    fill_cells(c, 1, 0, w - 2, 0, CELL(b->horizontal, fc, 0));
    fill_cells(c, 1, h - 1, w - 2, h - 1, CELL(b->horizontal, fc, 0));
    fill_cells(c, 0, 1, 0, h - 2, CELL(b->vertical, fc, 0));
    fill_cells(c, w - 1, 1, w - 1, h - 2, CELL(b->vertical, fc, 0));
    put_cell(c, 0, 0, CELL(b->top_left, fc, 0));
    put_cell(c, w - 1, 0, CELL(b->top_right, fc, 0));
    put_cell(c, 0, h - 1, CELL(b->bottom_left, fc, 0));
    put_cell(c, w - 1, h - 1, CELL(b->bottom_right, fc, 0));
    set_panel(&frame.panels[id - 1], 1, 1, w - 2, h - 2, to_rgb121(graphics_fcolour));
}

static Overlay *get_overlay(const char *arg) {
    const MMINTEGER id = getinteger(arg);
    int_check(id, 1, frame.num_panels);
    Overlay *ov = find_overlay((int) id);
    if (!ov) error_throw_ex(kError, "Not an overlay panel");
    return ov;
}

/** FRAME SHOW id, x, y */
static void frame_show(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc < 5) ERROR_ARGUMENT_COUNT;
    const int id = get_overlay(argv[0])->id;
    const int x = getint(argv[2], 0, frame.main.w - 1);
    const int y = getint(argv[4], 0, frame.main.h - 1);
    Overlay *ov = find_overlay(id);  // now: a FUNCTION in x or y can have moved them
    if (!ov) error_throw_ex(kError, "Not an overlay panel");
    ov->ox = x;
    ov->oy = y;
    ov->visible = true;
    ov->zorder = ++frame.zcounter;
    frame.last_panel = ov->id;
}

/** FRAME HIDE id */
static void frame_hide(const char *p) {
    Overlay *ov = get_overlay(p);
    ov->visible = false;
    if (frame.last_panel == ov->id) {
        frame.last_panel = 0;
        restore_inverted();
    }
}

/** FRAME DESTROY id */
static void frame_destroy(const char *p) {
    Overlay *ov = get_overlay(p);
    Panel *panel = &frame.panels[ov->id - 1];
    free(panel->virt.cells);
    memset(panel, 0, sizeof(*panel));
    free(ov->cells.cells);
    frame.num_overlays--;
    memmove(ov, ov + 1, (frame.num_overlays - (ov - frame.overlays)) * sizeof(Overlay));
}

/** FRAME VBUF panel, width, height */
static void frame_vbuf(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc < 5) ERROR_ARGUMENT_COUNT;
    const int id = get_panel_id(argv[0]);
    const int w = getint(argv[2], 1, FRAME_MAX_VSIDE);
    const int h = getint(argv[4], 1, FRAME_MAX_VSIDE);
    if ((int64_t) w * h > FRAME_MAX_VCELLS) error_throw(kOutOfMemory);
    Panel *panel = panel_of(id);
    uint16_t *cells = frame_alloc((size_t) w * h, sizeof(uint16_t));
    free(panel->virt.cells);
    panel->virt = (Cells) { cells, w, h };
    fill_cells(&panel->virt, 0, 0, w - 1, h - 1, CELL(' ', panel->fc, panel->bc));
    panel->cx = panel->cy = panel->sx = panel->sy = 0;
}

/** FRAME SCROLL panel, x, y */
static void frame_scroll(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc < 5) ERROR_ARGUMENT_COUNT;
    const int id = get_panel_id(argv[0]);
    if (!panel_of(id)->virt.cells) error_throw_ex(kError, "Panel has no virtual buffer");
    const MMINTEGER sx = getinteger(argv[2]);
    int_check(sx, 0, panel_of(id)->virt.w - (panel_of(id)->x2 - panel_of(id)->x1 + 1));
    const MMINTEGER sy = getinteger(argv[4]);
    Panel *panel = panel_of(id);
    if (!panel->virt.cells) error_throw_ex(kError, "Panel has no virtual buffer");
    int_check(sx, 0, panel->virt.w - (panel->x2 - panel->x1 + 1));
    int_check(sy, 0, panel->virt.h - (panel->y2 - panel->y1 + 1));
    panel->sx = sx;
    panel->sy = sy;
}

static void frame_write(void) {
    (void) frame_render();
    int x, y;
    if (frame.cursor_on && cursor_position(frame.last_panel, &x, &y)) show_cursor(x, y);
}

/** FRAME x, y, text$ [, fc [, bc]] */
static void frame_text(const char *p) {
    getargs(&p, 9, DELIM_COMMA);
    if (argc < 5) ERROR_SYNTAX;
    int x = getint(argv[0], 0, frame.main.w - 1);
    int y = getint(argv[2], 0, frame.main.h - 1);
    const uint8_t *s = (const uint8_t *) getCstring(argv[4]);
    const uint8_t fc = has_arg(6) ? get_colour(argv[6]) : to_rgb121(graphics_fcolour);
    const uint8_t bc = has_arg(8) ? get_colour(argv[8]) : 0;
    for (; *s; s++) {
        if (x == frame.main.w) {
            x = 0;
            y++;
        }
        put_cell(&frame.main, x++, y, CELL(*s, fc, bc));
    }
}

void cmd_frame(void) {
    const char *p;
    if (checkstring(cmdline, "CREATE")) {
        frame_create();
        return;
    }
    if (!frame.main.cells) {
        error_throw_ex(kError, checkstring(cmdline, "CLOSE")
                ? "Frame does not exist" : "Frame not created");
    }

    if ((p = checkstring(cmdline, "BOX"))) {
        frame_box(p);
    } else if ((p = checkstring(cmdline, "CLEAR"))) {
        memset(frame.main.cells, 0, frame.main.w * frame.main.h * sizeof(uint16_t));
        frame_free_panels();
    } else if ((p = checkstring(cmdline, "CLOSE"))) {
        frame_reset();
    } else if ((p = checkstring(cmdline, "CLS"))) {
        frame_cls(p);
    } else if ((p = checkstring(cmdline, "COLOUR"))) {
        getargs(&p, 5, DELIM_COMMA);
        if (argc < 3) ERROR_ARGUMENT_COUNT;
        const int id = get_panel_id(argv[0]);
        const uint8_t fc = get_colour(argv[2]);
        const int bc = has_arg(4) ? get_colour(argv[4]) : -1;
        Panel *panel = panel_of(id);
        panel->fc = fc;
        if (bc >= 0) panel->bc = bc;
    } else if ((p = checkstring(cmdline, "CURSOR"))) {
        frame_cursor(p);
    } else if ((p = checkstring(cmdline, "DESTROY"))) {
        frame_destroy(p);
    } else if ((p = checkstring(cmdline, "HIDE"))) {
        frame_hide(p);
    } else if ((p = checkstring(cmdline, "HLINE"))) {
        frame_hline(p);
    } else if ((p = checkstring(cmdline, "INPUT"))) {
        frame_input(p);
    } else if ((p = checkstring(cmdline, "OVERLAY"))) {
        frame_overlay(p);
    } else if ((p = checkstring(cmdline, "PANEL"))) {
        frame_panel(p);
    } else if ((p = checkstring(cmdline, "PRINT"))) {
        frame_print(p);
    } else if ((p = checkstring(cmdline, "SCROLL"))) {
        frame_scroll(p);
    } else if ((p = checkstring(cmdline, "SHOW"))) {
        frame_show(p);
    } else if ((p = checkstring(cmdline, "TITLE"))) {
        frame_title(p);
    } else if ((p = checkstring(cmdline, "VBUF"))) {
        frame_vbuf(p);
    } else if ((p = checkstring(cmdline, "WRITE"))) {
        frame_write();
    } else {
        frame_text(cmdline);
    }
}

// ---------------------------------------------------------------------------
// FRAME()
// ---------------------------------------------------------------------------

void fun_frame(void) {
    const char *p;

    if (checkstring(ep, "WIDTH")) {
        iret = frame.main.w;
    } else if (checkstring(ep, "HEIGHT")) {
        iret = frame.main.h;
    } else if (checkstring(ep, "PANELS")) {
        iret = 0;
        for (int i = 0; i < frame.num_panels; i++) iret += frame.panels[i].active;
    } else if (checkstring(ep, "OVERLAYS")) {
        iret = frame.num_overlays;
    } else if (checkstring(ep, "INKEY")) {
        if (!frame.main.cells) error_throw_ex(kError, "Frame not created");
        int x, y;
        if (cursor_position(frame.last_panel, &x, &y)) blink_cursor(x, y);
        fun_inkey();  // Enter as INKEY$ gives it
        return;
    } else if ((p = checkstring(ep, "PW"))) {
        const Panel *panel = get_panel(p);
        iret = panel->x2 - panel->x1 + 1;
    } else if ((p = checkstring(ep, "PH"))) {
        const Panel *panel = get_panel(p);
        iret = panel->y2 - panel->y1 + 1;
    } else if ((p = checkstring(ep, "PX"))) {
        iret = get_panel(p)->cx;
    } else if ((p = checkstring(ep, "PY"))) {
        iret = get_panel(p)->cy;
    } else if ((p = checkstring(ep, "FC"))) {
        iret = get_panel(p)->fc;
    } else if ((p = checkstring(ep, "BC"))) {
        iret = get_panel(p)->bc;
    } else if ((p = checkstring(ep, "VW"))) {
        iret = get_panel(p)->virt.w;
    } else if ((p = checkstring(ep, "VH"))) {
        iret = get_panel(p)->virt.h;
    } else if ((p = checkstring(ep, "SX"))) {
        iret = get_panel(p)->sx;
    } else if ((p = checkstring(ep, "SY"))) {
        iret = get_panel(p)->sy;
    } else if ((p = checkstring(ep, "ACTIVE"))) {
        const MMINTEGER id = getinteger(p);
        int_check(id, 1, frame.num_panels);
        iret = frame.panels[id - 1].active;
    } else if ((p = checkstring(ep, "VISIBLE"))) {
        const MMINTEGER id = getinteger(p);
        int_check(id, 1, frame.num_panels);
        const Overlay *ov = find_overlay((int) id);
        if (!ov) error_throw_ex(kError, "Panel % is not an overlay", (int) id);
        iret = ov->visible;
    } else if ((p = checkstring(ep, "CELL"))) {
        getargs(&p, 3, DELIM_COMMA);
        if (argc != 3) ERROR_ARGUMENT_COUNT;
        const int x = getint(argv[0], 0, frame.main.w - 1);
        const int y = getint(argv[2], 0, frame.main.h - 1);
        iret = get_cell(&frame.main, x, y);
    } else if ((p = checkstring(ep, "PCELL"))) {
        getargs(&p, 5, DELIM_COMMA);
        if (argc != 5) ERROR_ARGUMENT_COUNT;
        int ox, oy, pw, ph;
        const int id = get_panel_id(argv[0]);
        (void) text_cells(id, &ox, &oy, &pw, &ph);
        const int x = getint(argv[2], 0, pw - 1);
        const int y = getint(argv[4], 0, ph - 1);
        (void) panel_of(id);
        const Cells *c = text_cells(id, &ox, &oy, &pw, &ph);  // where they are now
        iret = get_cell(c, ox + x, oy + y);
    } else {
        error_throw_ex(kError, "Unknown FRAME function");
    }
    targ = T_INT;  // after the arguments: working one out as a float changes it
}
