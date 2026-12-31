/*-*****************************************************************************

MMBasic for Linux (MMB4L)

gui.c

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
   be displayed on the console at startup (additional copyright messages may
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

#include <ctype.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "error.h"
#include "fonttbl.h"
#include "gui.h"
#include "interrupt.h"
#include "mmb4l.h"
#include "mouse.h"
#include "pointer.h"
#include "utility.h"
#include "../core/thread.h"

// The drawing and what a press does are those of the CMM2 V8 (Src/GUI.c), which are the
// PicoMite's (graphics/GUI.c): the same pixels at the same size of screen and font.

// Percent brighter or darker.
#define SIDE_BRIGHT  -25
#define SIDE_DULL    -50
#define DISABLED     -55

#define CAPTION_SHIFT  2  // of a button that is down
#define MAX_LINES  GUI_CAPTION_LINES

#define LIST_NOTHING     -1
#define LIST_OPENING     -2  // the touch that opened it is still held
#define LIST_ARROW       -3
#define LIST_OUTSIDE     -4
#define LIST_ARROW_UP    -5
#define LIST_ARROW_DOWN  -6

GuiDefaults gui_defaults;
int gui_ref = 0;
int gui_last_ref = 0;
int gui_open_ref = 0;
char gui_open_text[STRINGSIZE] = "";

static GuiControl *gui_controls[GUI_MAX_CONTROLS + 1];  // the first is not used
static int gui_highest = 0;                             // no control has a higher number
static bool gui_active = false;
static uint32_t gui_pages = 1;
static bool gui_open_waits = false;  // the keypad or list opens after the interrupt routine
static MmSurfaceId gui_open_on = GRAPHICS_NONE;  // where it is drawn, and the background of its keys
static MmGraphicsColour gui_open_back;

static int key_down = -1;       // the key of the keypad that is touched
static bool key_alt = false;    // the keypad's other keys
static bool key_lower = false;

// A press that is held repeats: a spin box, the arrows of a list, a slider.
static uint32_t touch_repeat_ms = 0;
static uint32_t touch_ms = 0;
static int touch_x = 0;
static int touch_y = 0;
static bool list_repeats = false;
static int slider_ref = 0;

// The surface that is drawn on, between draw_begin() and draw_end(), and what is set meanwhile.
static MmSurface *on = NULL;
static uint32_t saved_font;
static bool saved_y_up;

static void gui_task(void);
static void gui_draw(int n);
static void keyboard_open(void);
static void keyboard_touch(void);
static void keyboard_release(void);
static void keyboard_close(bool cancel);
static void keys_erase(bool is_text);
static void keyboard_draw(void);
static void keyboard_draw_key(int key, bool pressed);
static void format_draw_keys(int pressed);
static void format_open(void);
static void format_touch(void);
static void format_release(void);
static void format_close(bool cancel);
static void list_open(int n);
static void list_draw(int n);
static void list_touch(int n);
static void list_release(int n);
static void list_close(int n);

GuiControl *gui_control(int n) {
    return n >= 1 && n <= gui_highest ? gui_controls[n] : NULL;
}

bool gui_is_on_page(int n) {
    const GuiControl *c = gui_control(n);
    return c && (gui_pages & (1u << c->page));
}

void gui_reset(void) {
    interrupt_set_gui_task(NULL);
    gui_active = false;
    for (int n = 1; n <= gui_highest; ++n) {
        free(gui_controls[n]);
        gui_controls[n] = NULL;
    }
    gui_highest = 0;
    gui_ref = gui_last_ref = gui_open_ref = 0;
    gui_open_waits = false;
    gui_pages = 1;
    key_down = -1;
    key_alt = key_lower = false;
    touch_repeat_ms = 0;
    list_repeats = false;
    slider_ref = 0;
    gui_defaults = (GuiDefaults) {
        .width = 100,
        .height = 100,
        .fcolour = graphics_fcolour,
        .bcolour = graphics_bcolour,
        .inc = 1,
        .min = -(MMFLOAT) FLT_MAX,
        .max = FLT_MAX,
    };
}

void gui_start(void) {
    if (gui_active) return;
    gui_active = true;
    pointer_forget_touches();  // a press before is not the GUI's
    interrupt_set_gui_task(gui_task);
    gui_defaults.fcolour = graphics_fcolour;
    gui_defaults.bcolour = graphics_bcolour;
    // The CMM2 shows a pointer that goes with the mouse; elsewhere the computer's own is there.
    if (mmb_features.has_cmd_page && !pointer_is_on() && mouse_screen()) {
        pointer_on(pointer_shape(), mouse_state.x, mouse_state.y);
        pointer_link(true);
    }
}

/** The surface a control is drawn on. */
static MmSurface *gui_surface(const GuiControl *c) {
    // With one screen it is what the program writes to, as on the PicoMite and the CMM2.
    if (mmb_features.graphics_type != kGraphicsTypeMmb4l) return graphics_current;
    return graphics_surface_exists(c->surface) ? &graphics_surfaces[c->surface] : NULL;
}

static bool draw_begin(MmSurface *surface, uint32_t font) {
    if (!surface) return false;
    on = surface;
    saved_font = graphics_font;
    saved_y_up = graphics_y_up;
    graphics_font = font;
    graphics_y_up = false;  // the controls are where the mouse counts, from the top
    return true;
}

static void draw_end(void) {
    graphics_font = saved_font;
    graphics_y_up = saved_y_up;
    on = NULL;
}

static MmGraphicsColour brighter(MmGraphicsColour colour, int percent) {
    if (percent == 0 || colour <= 0) return colour;
    int rgb[3] = { (colour >> 16) & 0xFF, (colour >> 8) & 0xFF, colour & 0xFF };
    for (int i = 0; i < 3; ++i) rgb[i] = max(0, min(255, rgb[i] + rgb[i] * percent / 100));
    return RGB(rgb[0], rgb[1], rgb[2], 0xFF);
}

/** A line or a border in the state of its control. */
static MmGraphicsColour shown(MmGraphicsColour colour, int state) {
    if (state & GUI_HIDDEN) return graphics_bcolour;
    return state & (GUI_DISABLED | GUI_COVERED) ? brighter(colour, DISABLED) : colour;
}

/** A face or a background in the state of its control. */
static MmGraphicsColour shown_fill(MmGraphicsColour colour, int state) {
    return !(state & GUI_HIDDEN) && colour == graphics_bcolour ? colour : shown(colour, state);
}

static void draw_line(int x1, int y1, int x2, int y2, MmGraphicsColour colour, int state) {
    (void) graphics_draw_line(on, x1, y1, x2, y2, 1, shown(colour, state));
}

static void draw_box(int x1, int y1, int x2, int y2, int width, MmGraphicsColour colour,
                     MmGraphicsColour fill, int state) {
    (void) graphics_draw_box(on, x1, y1, x2, y2, width, shown(colour, state),
                             shown_fill(fill, state));
}

static void draw_rbox(int x1, int y1, int x2, int y2, int radius, MmGraphicsColour colour,
                      MmGraphicsColour fill, int state) {
    (void) graphics_draw_rbox(on, x1, y1, x2, y2, radius, shown(colour, state),
                              shown_fill(fill, state));
}

static void draw_circle(int x, int y, int radius, int width, MmGraphicsColour colour,
                        MmGraphicsColour fill, int state) {
    if (radius < 1) return;
    (void) graphics_draw_circle(on, x, y, radius, width, shown(colour, state),
                                shown_fill(fill, state), 1.0);
}

static void draw_triangle(int x0, int y0, int x1, int y1, int x2, int y2, MmGraphicsColour colour,
                          MmGraphicsColour fill, int state) {
    (void) graphics_draw_triangle(on, x0, y0, x1, y1, x2, y2, shown(colour, state),
                                  shown_fill(fill, state));
}

/** Text; each '~' in it begins a line. */
static void draw_text(int x, int y, TextHAlign jh, TextVAlign jv, TextOrientation jo,
                      MmGraphicsColour fcolour, MmGraphicsColour bcolour, const char *s,
                      int state) {
    int lines = 1;
    for (const char *p = s; *p; ++p) lines += *p == '~' && lines < MAX_LINES;
    y -= (int) font_height(graphics_font) / 2 * (lines - 1);
    fcolour = shown(fcolour, state);
    bcolour = shown_fill(bcolour, state);
    for (int i = 0; i < lines; ++i) {
        char line[STRINGSIZE * 2];
        size_t length = i < lines - 1 ? strcspn(s, "~") : strlen(s);
        const char *next = s + length + (i < lines - 1);
        if (length >= sizeof(line)) length = sizeof(line) - 1;
        memcpy(line, s, length);
        line[length] = '\0';
        (void) graphics_draw_string(on, x, y, graphics_font, jh, jv, jo, fcolour, bcolour, line);
        y += font_height(graphics_font);
        s = next;
    }
}

static void draw_centred(int x, int y, MmGraphicsColour fcolour, MmGraphicsColour bcolour,
                         const char *s, int state) {
    draw_text(x, y, kAlignCenter, kAlignMiddle, kOrientNormal, fcolour, bcolour, s, state);
}

/** The caption beside a control. */
static void draw_beside(int x, int y, const GuiControl *c) {
    draw_text(x, y, kAlignLeft, kAlignMiddle, kOrientNormal, c->ccolour, graphics_bcolour, c->text,
              c->state);
}

static void draw_button_face(int x1, int y1, int x2, int y2, bool up, MmGraphicsColour colour,
                             int state) {
    const MmGraphicsColour light = brighter(colour, up ? SIDE_BRIGHT : SIDE_DULL);
    const MmGraphicsColour dark = brighter(colour, SIDE_DULL);
    for (int i = 0; i < GUI_SIDE_WIDTH; ++i) {
        draw_line(x1 + i, y1 + i, x2 - i, y1 + i, light, state);
        draw_line(x1 + i, y1 + i, x1 + i, y2 - i, light, state);
        draw_line(x1 + i, y2 - i, x2 - i, y2 - i, dark, state);
        draw_line(x2 - i, y1 + i, x2 - i, y2 - i, dark, state);
    }
    draw_box(x1 + GUI_SIDE_WIDTH, y1 + GUI_SIDE_WIDTH, x2 - GUI_SIDE_WIDTH, y2 - GUI_SIDE_WIDTH, 0,
             RGB_BLACK, colour, state);
}

/** "up|down" in two; false, and both the same, if there is only one. */
static bool split_caption(const GuiControl *c, char *up, char *down) {
    const char *bar = strchr(c->text, '|');
    snprintf(up, STRINGSIZE, "%.*s", bar ? (int) (bar - c->text) : MAXSTRLEN, c->text);
    snprintf(down, STRINGSIZE, "%.*s", MAXSTRLEN, bar ? bar + 1 : c->text);
    return bar != NULL;
}

static void draw_button(const GuiControl *c) {
    char up[STRINGSIZE], down[STRINGSIZE];
    const bool two = split_caption(c, up, down);
    const bool is_up = c->value == 0;
    const int shift = is_up || two ? 0 : CAPTION_SHIFT;
    draw_button_face(c->x1, c->y1, c->x2, c->y2, is_up, c->bcolour, c->state);
    draw_centred(c->x1 + (c->x2 - c->x1) / 2 + shift, c->y1 + (c->y2 - c->y1) / 2 + shift,
                 c->fcolour, c->bcolour, is_up ? up : down, c->state);
}

/** Where a switch can be touched: with two captions the half that is up. */
static void switch_active(const GuiControl *c, int *x1, int *x2) {
    const int half = c->x1 + (c->x2 - c->x1) / 2;
    const bool two = strchr(c->text, '|') != NULL;
    *x1 = two && c->value != 0 ? half : c->x1;
    *x2 = two && c->value == 0 ? half : c->x2;
}

static void draw_switch(const GuiControl *c) {
    char left[STRINGSIZE], right[STRINGSIZE];
    const bool two = split_caption(c, left, right);
    const bool is_up = c->value == 0;
    const int half = two ? c->x1 + (c->x2 - c->x1) / 2 : c->x2;
    const int y = c->y1 + (c->y2 - c->y1) / 2;
    const int left_dim = is_up ? 0 : -25;
    const int right_dim = is_up ? -25 : 0;
    const int left_shift = is_up ? 0 : CAPTION_SHIFT;
    const int right_shift = is_up ? CAPTION_SHIFT : 0;

    draw_button_face(c->x1, c->y1, half, c->y2, is_up, brighter(c->bcolour, left_dim), c->state);
    if (two) {
        draw_button_face(half, c->y1, c->x2, c->y2, !is_up, brighter(c->bcolour, right_dim),
                         c->state);
    }
    draw_centred(c->x1 + (half - c->x1) / 2 + left_shift, y + left_shift,
                 brighter(c->fcolour, two ? left_dim : 0), brighter(c->bcolour, left_dim), left,
                 c->state);
    if (two) {
        draw_centred(half + (c->x2 - half) / 2 + right_shift, y + right_shift,
                     brighter(c->fcolour, right_dim), brighter(c->bcolour, right_dim), right,
                     c->state);
    }
}

static void draw_checkbox(const GuiControl *c) {
    const int size = c->size;
    draw_box(c->x1, c->y1, c->x1 + size, c->y1 + size, GUI_SIDE_WIDTH, brighter(c->fcolour, -30),
             graphics_bcolour, c->state);
    draw_beside(c->x1 + size + size / 2, c->y1 + size / 2, c);
    if (c->value == 0) return;
    const int in = GUI_SIDE_WIDTH * 2;
    const int width = size / 28 + 1;
    for (int i = -width; i <= width; i++) {
        draw_line(c->x1 + i + in, c->y1 + in, c->x1 + size + i - in, c->y2 - in, c->fcolour,
                  c->state);
        draw_line(c->x1 + i + in, c->y2 - in, c->x1 + size + i - in, c->y1 + in, c->fcolour,
                  c->state);
    }
}

static bool is_in_frame(const GuiControl *frame, const GuiControl *radio) {
    const int x = radio->x1 + radio->size;
    const int y = radio->y1 + radio->size;
    return x > frame->x1 && x < frame->x2 && y > frame->y1 && y < frame->y2;
}

/** The other radio buttons of the same frame, or of the page, go up. */
static void release_radios(int n) {
    const GuiControl *c = gui_controls[n];
    const GuiControl *frame = NULL;
    for (int i = 1; i <= gui_highest && !frame; ++i) {
        const GuiControl *f = gui_controls[i];
        if (f && f->type == kGuiFrame && f->page == c->page && is_in_frame(f, c)) frame = f;
    }
    for (int i = 1; i <= gui_highest; ++i) {
        GuiControl *other = gui_controls[i];
        if (!other || i == n || other->type != kGuiRadio || other->page != c->page
                || other->value == 0 || (frame && !is_in_frame(frame, other))) {
            continue;
        }
        other->value = 0;
        gui_update(i);
    }
}

static void draw_radio(const GuiControl *c) {
    const int x = c->x1 + c->size;
    const int y = c->y1 + c->size;
    const int w = font_width(graphics_font);
    draw_circle(x, y, c->size, GUI_SIDE_WIDTH, brighter(c->fcolour, -30), graphics_bcolour,
                c->state);
    draw_beside(x + c->size + w - w / 4, y, c);
    if (c->value != 0) {
        draw_circle(x, y, c->size - GUI_SIDE_WIDTH * 3 / 2, 0, RGB_BLACK, c->fcolour, c->state);
    }
}

static void draw_led(const GuiControl *c) {
    const int x = c->x1 + c->size;
    const int y = c->y1 + c->size;
    const int w = font_width(graphics_font);
    draw_circle(x, y, c->size, 0, RGB_BLACK, RGB(160, 160, 160, 0xFF), c->state);
    draw_circle(x, y, c->size - GUI_SIDE_WIDTH / 2, 0, RGB_BLACK,
                brighter(c->fcolour, c->value == 0 ? -65 : 0), c->state);
    draw_beside(x + c->size + w - w / 4, y, c);
}

void gui_number_to_text(GuiControl *control) {
    memset(control->text, 0, STRINGSIZE);
    FloatToStr(control->text, control->value, 0, STR_AUTO_PRECISION, ' ');
}

static void draw_spinbox(GuiControl *c) {
    const int h = c->y2 - c->y1;
    const int z = h / 6;
    const int x1 = c->x1, x2 = c->x2, y1 = c->y1;
    const bool up = c->state & GUI_SPIN_UP;
    const bool down = c->state & GUI_SPIN_DOWN;
    draw_rbox(x1 + h, y1, x2 - h, c->y2, 10, c->fcolour, c->bcolour, c->state);
    gui_number_to_text(c);
    const int fits = max(0, (x2 - x1 - h * 2) / (int) font_width(graphics_font));
    if (fits < STRINGSIZE) c->text[fits] = '\0';
    draw_centred(x1 + (x2 - x1) / 2, y1 + h / 2, c->fcolour, c->bcolour, c->text, c->state);
    draw_triangle(x2 - h / 2, y1 + z, x2 - z, y1 + h - z, x2 - h + z, y1 + h - z,
                  up ? c->bcolour : c->fcolour, up ? c->fcolour : c->bcolour, c->state);
    draw_triangle(x1 + h / 2, y1 + h - z, x1 + z, y1 + z, x1 + h - z, y1 + z,
                  down ? c->bcolour : c->fcolour, down ? c->fcolour : c->bcolour, c->state);
}

static void draw_frame(const GuiControl *c) {
    draw_rbox(c->x1, c->y1, c->x2, c->y2, 10, c->fcolour, -1, c->state);
    draw_text(c->x1 + 15, c->y1, kAlignLeft, kAlignMiddle, kOrientNormal, c->fcolour,
              graphics_bcolour, c->text, c->state);
}

/** Marks the next character of a format box: the place that is to be filled. */
#define PLACE_MARK  '\xFF'

static void draw_displaybox(const GuiControl *c) {
    const bool selected = c->state & GUI_SELECTED;
    const MmGraphicsColour fcolour = selected ? c->bcolour : c->fcolour;
    const MmGraphicsColour bcolour = selected ? c->fcolour : c->bcolour;
    const int x = c->x1 + (c->x2 - c->x1) / 2;
    const int y = c->y1 + (c->y2 - c->y1) / 2;
    draw_rbox(c->x1, c->y1, c->x2, c->y2, 10, fcolour, bcolour, c->state);
    const char *mark = c->type == kGuiFormatbox ? strchr(c->text, PLACE_MARK) : NULL;
    if (mark && mark[1]) {
        char text[sizeof(c->text)];
        const int before = mark - c->text;
        const int w = font_width(graphics_font);
        snprintf(text, sizeof(text), "%.*s%s", before, c->text, mark + 1);
        draw_centred(x, y, fcolour, bcolour, text, c->state);
        const char place[] = { mark[1], '\0' };
        draw_text(x - (int) strlen(text) * w / 2 + before * w, y, kAlignLeft, kAlignMiddle,
                  kOrientNormal, bcolour, fcolour, place, c->state);
    } else if (strlen(c->text) > 2 && c->text[0] == '#' && c->text[1] == '#') {
        draw_centred(x, y, brighter(fcolour, DISABLED), bcolour, c->text + 2, c->state);
    } else {
        draw_centred(x, y, fcolour, bcolour, c->text, c->state);
    }
}

static void draw_caption(const GuiControl *c) {
    draw_text(c->x1, c->y1, c->halign, c->valign, c->orientation, c->fcolour, c->bcolour, c->text,
              c->state);
}

void gui_cursor_behind(int n) {
    const GuiControl *c = gui_control(n);
    MmSurface *surface = c ? &graphics_surfaces[c->surface] : NULL;
    if (!surface || c->orientation != kOrientNormal || !gui_is_on_page(n)) return;
    const char *line = c->text;
    int lines = 1;
    for (const char *p = strchr(line, '~'); p && lines < MAX_LINES; p = strchr(line, '~')) {
        line = p + 1;
        ++lines;
    }
    const int width = font_width(c->font) * strlen(line);
    const int height = font_height(c->font);
    int y = c->y1 - height / 2 * (lines - 1) + height * (lines - 1);
    if (c->valign == kAlignMiddle) y -= height / 2;
    if (c->valign == kAlignBottom) y -= height;
    surface->cursor_x = c->x1 + (c->halign == kAlignLeft ? width
            : c->halign == kAlignCenter ? width - width / 2 : 0);
    surface->cursor_y = y;
}

/** Where a value of a gauge is between 0 and 'span'. */
static int gauge_scale(const GuiControl *c, MMFLOAT value, int span) {
    if (c->max == c->min) return 0;
    const MMFLOAT at = (value - c->min) / (c->max - c->min) * span;
    return at <= -span ? -span : at >= 2 * span ? 2 * span : (int) at;
}

/** The three thresholds, each behind the one before, none beyond 'end'. */
static void gauge_thresholds(const GuiControl *c, int start, int end, int *at) {
    for (int i = 0; i < 3; ++i) {
        at[i] = gauge_scale(c, c->gauge.thresholds[i], end - start) + start;
        const int least = i ? at[i - 1] + 2 : start + 1;
        if (at[i] < least) at[i] = least;
    }
    for (int i = 0; i < 3; ++i) at[i] = min(at[i], end);
}

static MmGraphicsColour gauge_colour(const GuiControl *c, int at, const int *thresholds) {
    MmGraphicsColour colour = c->gauge.colours[0] >= 0 ? c->gauge.colours[0] : c->fcolour;
    for (int i = 0; i < 3; ++i) {
        if (at > thresholds[i]) colour = c->gauge.colours[i + 1];
    }
    return colour;
}

/** The dial goes from -225 to 45 degrees in steps of 3. */
static void draw_gauge(GuiControl *c) {
    const int start = -225, end = 45, step = 3;
    const int radius = c->x2, inner = radius * 3 / 4;
    GuiGauge *g = &c->gauge;
    int thresholds[3];
    gauge_thresholds(c, start, end, thresholds);
    const int angle = max(start, min(end, gauge_scale(c, c->value, end - start) + start));

    int from = min(angle, g->angle);
    int to = max(angle, g->angle);
    const bool all = !g->drawn || g->state != c->state || g->fcolour != c->fcolour
            || g->bcolour != c->bcolour;
    if (all) {
        from = start;
        to = end;
        g->length = SIZE_MAX;
        g->drawn = true;
        g->state = c->state;
        g->fcolour = c->fcolour;
        g->bcolour = c->bcolour;
    }

    for (int i = from; (all || angle != g->angle) && i <= to; i += step) {
        const double a = i * M_PI / 180, b = (i + step) * M_PI / 180;
        const int xo1 = c->x1 + cos(a) * radius, yo1 = c->y1 + sin(a) * radius;
        const int xo2 = c->x1 + cos(b) * radius, yo2 = c->y1 + sin(b) * radius;
        const int xi1 = c->x1 + cos(a) * radius * 0.75, yi1 = c->y1 + sin(a) * radius * 0.75;
        const int xi2 = c->x1 + cos(b) * radius * 0.75, yi2 = c->y1 + sin(b) * radius * 0.75;
        MmGraphicsColour colour = gauge_colour(c, i, thresholds);
        if (angle <= i && angle != end) {
            colour = g->colours[0] < 0 || thresholds[0] >= end ? c->bcolour : brighter(colour, -70);
        }
        draw_triangle(xo1, yo1, xo2, yo2, xi1, yi1, colour, colour, c->state);
        draw_triangle(xo2, yo2, xi1, yi1, xi2, yi2, colour, colour, c->state);
        draw_line(xo1, yo1, xo2, yo2, c->fcolour, c->state);
        draw_line(xi1, yi1, xi2, yi2, c->fcolour, c->state);
        if (i == start) draw_line(xi1, yi1, xo1, yo1, c->fcolour, c->state);
        if (i == end) draw_line(xi2, yi2, xo2, yo2, c->fcolour, c->state);
    }

    char text[STRINGSIZE + GUI_UNITS_SIZE + 2] = { 0 };
    FloatToStr(text, c->value, 0, max(0, min(16, (int) c->inc)), ' ');
    const size_t length = strlen(text);
    if (length < g->length) {
        draw_circle(c->x1, c->y1, inner - 2, 0, c->bcolour, c->bcolour, c->state);
    }
    g->length = length;
    if (*g->units) {
        strcat(text, "~");
        strcat(text, g->units);
    }
    draw_centred(c->x1, c->y1, gauge_colour(c, angle, thresholds), c->bcolour, text, c->state);
    g->angle = angle;
}

/** A piece of a bar from 'from' to 'to', from the left or from the bottom. */
static void bargauge_part(const GuiControl *c, int from, int to, MmGraphicsColour colour) {
    if (c->x2 < c->y2) {
        const int bottom = c->y1 + c->y2 - 1;
        draw_box(c->x1 + 1, bottom - to, c->x1 + c->x2 - 1, bottom - from, 0, colour, colour,
                 c->state);
    } else {
        draw_box(c->x1 + 1 + from, c->y1 + 1, c->x1 + 1 + to, c->y1 + c->y2 - 1, 0, colour, colour,
                 c->state);
    }
}

static void draw_bargauge(const GuiControl *c) {
    const int length = max(c->x2, c->y2) - 2;
    const int right = c->x1 + c->x2;
    const int bottom = c->y1 + c->y2;
    int ends[4];
    gauge_thresholds(c, 0, length, ends);
    ends[3] = length;
    const int value = max(0, min(length, gauge_scale(c, c->value, length)));

    draw_line(c->x1, c->y1, right, c->y1, c->fcolour, c->state);
    draw_line(c->x1, c->y1, c->x1, bottom, c->fcolour, c->state);
    draw_line(c->x1, bottom, right, bottom, c->fcolour, c->state);
    draw_line(right, c->y1, right, bottom, c->fcolour, c->state);

    int end = 0;
    for (int i = 0; i < 4 && end < value; ++i) {
        const int start = i ? end + 1 : 0;
        const int next = min(value, ends[i]);
        const MmGraphicsColour colour = i || c->gauge.colours[0] >= 0 ? c->gauge.colours[i]
                                                                      : c->fcolour;
        if (next > start) bargauge_part(c, start, next, colour);
        end = max(end, next);
    }
    if (end < length) bargauge_part(c, end, length, c->bcolour);
}

static void draw_slider(const GuiControl *c) {
    const int w = c->x2 - c->x1, h = c->y2 - c->y1;
    const bool across = w >= h;
    const int thick = across ? h : w;
    const MmGraphicsColour groove = brighter(c->fcolour, DISABLED);
    const MmGraphicsColour edge = brighter(c->fcolour, -20);
    MMFLOAT part = c->max != c->min ? (c->value - c->min) / (c->max - c->min) : 0;
    part = part < 0 ? 0 : part > 1 ? 1 : part;
    draw_box(c->x1, c->y1, c->x2, c->y2, 0, c->bcolour, c->bcolour, c->state);

    const int first = (across ? c->x1 : c->y1) + thick / 2;
    const int last = max(first + 1, (across ? c->x2 : c->y2) - thick / 2);
    const int middle = (across ? c->y1 : c->x1) + thick / 2;
    const int side1 = middle - thick / 8, side2 = middle + thick / 8;
    const int round = (side2 - side1) / 2;
    const int beyond = thick / 4;
    if (across) {
        const int x = first + (int) (part * (last - first) + 0.5);
        draw_rbox(first - beyond, side1, last + beyond, side2, round, groove, groove, c->state);
        draw_rbox(first - beyond, side1, x, side2, round, c->fcolour, c->fcolour, c->state);
        draw_rbox(x - thick / 2, c->y1, x + thick / 2, c->y2, thick / 3, edge, c->fcolour,
                  c->state);
    } else {
        const int y = last - (int) (part * (last - first) + 0.5);
        draw_rbox(side1, first - beyond, side2, last + beyond, round, groove, groove, c->state);
        draw_rbox(side1, y, side2, last + beyond, round, c->fcolour, c->fcolour, c->state);
        draw_rbox(c->x1, y - thick / 2, c->x2, y + thick / 2, thick / 3, edge, c->fcolour,
                  c->state);
    }
}

/** Item n of a list, cut to 'width' pixels. */
static void list_item(const GuiList *list, int n, int width, char *out) {
    *out = '\0';
    if (n < 0 || n >= list->count || width <= 0) return;
    const unsigned char *item = (const unsigned char *) list->items + (size_t) n * list->stride;
    const int fits = width / (int) font_width(graphics_font);
    const int length = min(min(*item, list->stride - 1), fits);
    memcpy(out, item + 1, length);
    out[length] = '\0';
}

static void draw_listbox(const GuiControl *c) {
    const int h = c->y2 - c->y1, z = h / 4;
    const int half = font_width(graphics_font) / 2;
    draw_rbox(c->x1, c->y1, c->x2, c->y2, 10, c->fcolour, c->bcolour, c->state);
    draw_triangle(c->x2 - h / 2, c->y2 - z, c->x2 - h + z, c->y1 + z, c->x2 - z, c->y1 + z,
                  c->fcolour, c->bcolour, c->state);
    char text[STRINGSIZE];
    list_item(&c->list, (int) c->value, c->x2 - h - c->x1 - half, text);
    draw_text(c->x1 + half, c->y1 + h / 2, kAlignLeft, kAlignMiddle, kOrientNormal, c->fcolour,
              c->bcolour, text, c->state);
}

static void gui_draw(int n) {
    GuiControl *c = gui_control(n);
    if (!c) return;
    // Another control may be drawn from here: the radio buttons beside this one.
    if (c->type == kGuiRadio && c->value != 0) release_radios(n);
    if (!draw_begin(gui_surface(c), c->font)) return;
    switch (c->type) {
        case kGuiButton:     draw_button(c); break;
        case kGuiSwitch:     draw_switch(c); break;
        case kGuiRadio:      draw_radio(c); break;
        case kGuiCheckbox:   draw_checkbox(c); break;
        case kGuiLed:        draw_led(c); break;
        case kGuiSpinbox:    draw_spinbox(c); break;
        case kGuiFrame:      draw_frame(c); break;
        case kGuiNumberbox:
        case kGuiTextbox:
        case kGuiFormatbox:
        case kGuiDisplaybox: draw_displaybox(c); break;
        case kGuiCaption:    draw_caption(c); break;
        case kGuiGauge:      draw_gauge(c); break;
        case kGuiBargauge:   draw_bargauge(c); break;
        case kGuiListbox:    gui_find_items((GuiList *) &c->list); draw_listbox(c); break;
        case kGuiSlider:     draw_slider(c); break;
        case kGuiArea:
        case kGuiNone:       break;
    }
    draw_end();
}

static bool is_shown(int n) {
    return gui_is_on_page(n) && !(gui_controls[n]->state & GUI_HIDDEN);
}

static bool covering = false;  // all are drawn, and what is open after them

/** Over a control that was drawn under it. */
static void draw_open_again(void) {
    if (!gui_open_ref || gui_open_waits || covering) return;
    const MmSurface *s = gui_surface(gui_controls[gui_open_ref]);
    if (!s || s->id != gui_open_on) return;  // the program writes to another page
    const GuiType type = gui_controls[gui_open_ref]->type;
    if (type == kGuiListbox) {
        list_draw(gui_open_ref);
    } else {
        const int pressed = key_down;
        const MmGraphicsColour back = graphics_bcolour;
        graphics_bcolour = gui_open_back;
        keys_erase(type == kGuiTextbox);  // the gaps between the keys too
        graphics_bcolour = back;
        if (type == kGuiFormatbox) {
            format_draw_keys(pressed);
        } else {
            keyboard_draw();
            if (pressed >= 0) keyboard_draw_key(pressed, true);
        }
        key_down = pressed;
    }
}

void gui_update(int n) {
    if (!is_shown(n)) return;
    gui_draw(n);
    if (n != gui_open_ref) draw_open_again();
}

void gui_redraw(int n) {
    GuiControl *c = gui_control(n);
    if (!c) return;
    c->gauge.drawn = false;
    gui_update(n);
}

/** A control that is touched no longer is: it goes away, or is disabled. */
static void gui_let_go(int n) {
    GuiControl *c = gui_control(n);
    if (!c || n != gui_ref) return;
    if (c->type == kGuiButton) c->value = 0;
    c->state &= ~(GUI_SPIN_UP | GUI_SPIN_DOWN);
    gui_ref = gui_last_ref = 0;
    slider_ref = 0;
}

MmResult gui_add(int n, const GuiControl *control) {
    GuiControl *c = malloc(sizeof(GuiControl));
    if (!c) return kOutOfMemory;
    *c = *control;
    gui_controls[n] = c;
    gui_highest = max(gui_highest, n);
    gui_update(n);
    return kOk;
}

void gui_delete(int n) {
    if (!gui_control(n)) return;
    if (n == gui_open_ref) gui_cancel();
    gui_set_state(n, GUI_HIDDEN);
    if (n == gui_last_ref) gui_last_ref = 0;
    free(gui_controls[n]);
    gui_controls[n] = NULL;
    while (gui_highest && !gui_controls[gui_highest]) gui_highest--;
}

void gui_set_state(int n, int state) {
    GuiControl *c = gui_control(n);
    if (!c) return;
    if (n == gui_open_ref && (state & (GUI_HIDDEN | GUI_DISABLED))) gui_cancel();  // its keypad or list goes with it
    gui_let_go(n);
    const bool was_shown = is_shown(n);
    c->state |= state;
    // Hidden it is drawn once more, in the colour of the background.
    if (!was_shown) return;
    gui_draw(n);
    if (n != gui_open_ref) draw_open_again();
}

void gui_hide_all(void) {
    for (int n = 1; n <= gui_highest; ++n) {
        if (gui_is_on_page(n) && gui_surface(gui_controls[n]) == graphics_current) {
            gui_set_state(n, GUI_HIDDEN);
        }
    }
}

void gui_clear_state(int n, int state) {
    GuiControl *c = gui_control(n);
    if (!c) return;
    gui_let_go(n);
    c->state &= ~state;
    gui_update(n);
}

void gui_cover_all(bool covered) {
    covering = true;
    for (int n = 1; n <= gui_highest; ++n) {
        GuiControl *c = gui_controls[n];
        if (!c || (covered && n == gui_open_ref)) continue;
        c->state = covered ? c->state | GUI_COVERED : c->state & ~GUI_COVERED;
        gui_update(n);
    }
    covering = false;
}

void gui_show_pages(uint32_t pages) {
    // What is open belongs to a control that may go.
    if (gui_open_ref && !(pages & (1u << gui_controls[gui_open_ref]->page))) gui_cancel();
    const uint32_t before = gui_pages;
    for (int n = 1; n <= gui_highest; ++n) {
        GuiControl *c = gui_controls[n];
        if (!is_shown(n) || (pages & (1u << c->page))) continue;
        gui_let_go(n);
        c->state |= GUI_HIDDEN;
        gui_draw(n);
        c->state &= ~GUI_HIDDEN;
    }
    draw_open_again();
    gui_pages = pages;
    for (int n = 1; n <= gui_highest; ++n) {
        if (gui_controls[n] && !(before & (1u << gui_controls[n]->page))) gui_update(n);
    }
}

// ---- The keypad of a number box and the keyboard of a text box ----

#define KEY_ENTER       2
#define KEY_CANCEL_ALT  1
#define KEY_DELETE_ALT  9

#define TEXT_KEY_SPACE   9
#define TEXT_KEY_ENTER  10
#define TEXT_KEY_CANCEL 11
#define TEXT_KEY_SHIFT  21
#define TEXT_KEY_DELETE 32

#define NUMBER_KEYS  12
#define TEXT_KEYS    33

// From the bottom left key to the right and up, the second of each with "Alt".
static const char *const NUMBER_CAPTIONS[NUMBER_KEYS][2] = {
    { "Alt", "123" }, { "0", "Can" }, { "Ent", "Ent" }, { "1", "." }, { "2", "" },  { "3", "" },
    { "4", "+" },     { "5", "-" },   { "6", "E" },     { "7", "Del" }, { "8", "CE" }, { "9", "" },
};

// Upper case, its "&12", lower case, its "&12"; the shift key's arrow is drawn.
static const char *const TEXT_CAPTIONS[TEXT_KEYS][4] = {
    { "&12", "ABC", "&12", "ABC" }, { "Z", "+", "z", "[" },   { "X", "-", "x", "]" },
    { "C", "=", "c", "{" },         { "V", "?", "v", "}" },   { "B", ":", "b", "|" },
    { "N", "/", "n", "\\" },        { "M", ",", "m", "," },   { ".", ".", ".", "." },
    { "[ ]", "[ ]", "[ ]", "[ ]" }, { "Ent", "Ent", "Ent", "Ent" },
    { "Can", "Can", "Can", "Can" }, { "A", "!", "a", "_" },   { "S", "@", "s", "/" },
    { "D", "#", "d", "<" },         { "F", "$", "f", ">" },   { "G", "%", "g", ":" },
    { "H", "&", "h", ";" },         { "J", "*", "j", "^" },   { "K", "(", "k", "'" },
    { "L", ")", "l", "-" },         { " ", " ", " ", " " },
    { "Q", "1", "q", "1" },         { "W", "2", "w", "2" },   { "E", "3", "e", "3" },
    { "R", "4", "r", "4" },         { "T", "5", "t", "5" },   { "Y", "6", "y", "6" },
    { "U", "7", "u", "7" },         { "I", "8", "i", "8" },   { "O", "9", "o", "9" },
    { "P", "0", "p", "0" },         { "Del", "Del", "Del", "Del" },
};

static const char *key_caption(int key, bool is_text) {
    return is_text ? TEXT_CAPTIONS[key][key_lower * 2 + key_alt] : NUMBER_CAPTIONS[key][key_alt];
}

typedef struct {
    int x1, y1, x2, y2;
} KeyBox;

/** Where a key is: in the half of the screen its control is not in. */
static KeyBox key_box(int key, bool is_text) {
    const GuiControl *c = gui_controls[gui_open_ref];
    const MmSurface *s = gui_surface(c);
    const int screen_w = s ? s->width : 0, screen_h = s ? s->height : 0;
    int across, w, h, gap, right, bottom;
    if (is_text) {
        across = 11;
        gap = 4;
        if (screen_w == 800) {
            w = 69;
            h = 77;
        } else if (screen_w == 480) {
            w = 40;
            h = 41;
        } else {
            gap = 2;
            w = (screen_w - gap * 10) / 11;
            h = (screen_h / 2 - gap * 2) / 3;
        }
        bottom = c->y2 > screen_h / 2 ? (h + gap) * 3 : screen_h + gap;
        right = screen_w + gap / 2;
    } else {
        across = 3;
        gap = 5;
        w = h = min(80, (min(screen_w, screen_h) - gap * 3) / 4);
        bottom = c->y1 + h / 2 > screen_h / 2 ? (h + gap) * 4 : screen_h + gap;
        right = c->x1 + w / 2 > screen_w / 2 ? (w + gap) * 3 : screen_w + gap;
    }
    KeyBox box;
    box.x1 = right - (across - key % across) * (w + gap);
    box.y1 = bottom - (key / across + 1) * (h + gap);
    box.x2 = box.x1 + w;
    box.y2 = box.y1 + h;
    return box;
}

/** Between draw_begin() and draw_end(). */
static void key_draw(int key, bool is_text, const char *caption, MmGraphicsColour fcolour,
                     MmGraphicsColour bcolour) {
    const KeyBox b = key_box(key, is_text);
    const uint32_t font = graphics_font;
    const int size = is_text ? on->width : on->height;
    const int large = is_text ? 600 : 240, middle = is_text ? 400 : 160;
    (void) graphics_set_font(size > large ? 4 : size > middle ? 2 : 1, 1);
    draw_rbox(b.x1, b.y1, b.x2, b.y2, 10, fcolour, bcolour, 0);
    const int x = b.x1 + (b.x2 - b.x1) / 2;
    if (is_text && *caption == ' ') {
        for (int i = 0; i < (b.x2 - b.x1) / 3; ++i) {
            const int y = b.y1 + i + (b.y2 - b.y1) / 3;
            draw_line(x - i / 2, y, x + i / 2, y, fcolour, 0);
        }
    } else {
        draw_centred(x, b.y1 + (b.y2 - b.y1) / 2, fcolour, bcolour, caption, 0);
    }
    graphics_font = font;
}

/** The key at the touch, -1 for none. */
static int key_touched(bool is_text) {
    for (int i = 0; i < (is_text ? TEXT_KEYS : NUMBER_KEYS); ++i) {
        const KeyBox b = key_box(i, is_text);
        if (touch_x > b.x1 && touch_x < b.x2 && touch_y > b.y1 && touch_y < b.y2) return i;
    }
    return -1;
}

static void keys_erase(bool is_text) {
    if (gui_open_waits) return;  // not drawn yet
    GuiControl *c = gui_controls[gui_open_ref];
    const KeyBox top_left = key_box(is_text ? 22 : 9, is_text);
    const KeyBox bottom_right = key_box(is_text ? 10 : 2, is_text);
    if (draw_begin(gui_surface(c), c->font)) {
        draw_box(top_left.x1, top_left.y1, bottom_right.x2, bottom_right.y2, 0, RGB_BLACK,
                 graphics_bcolour, 0);
        draw_end();
    }
    key_down = -1;
}

static void keyboard_draw(void) {
    GuiControl *c = gui_controls[gui_open_ref];
    const bool is_text = c->type == kGuiTextbox;
    if (draw_begin(gui_surface(c), c->font)) {
        for (int i = 0; i < (is_text ? TEXT_KEYS : NUMBER_KEYS); ++i) {
            key_draw(i, is_text, key_caption(i, is_text), c->fcolour, c->bcolour);
        }
        draw_end();
    }
    key_down = -1;
}

static void keyboard_open(void) {
    keys_erase(gui_controls[gui_open_ref]->type == kGuiTextbox);
    keyboard_draw();
}

static void keyboard_draw_key(int key, bool pressed) {
    GuiControl *c = gui_controls[gui_open_ref];
    const bool is_text = c->type == kGuiTextbox;
    if (!draw_begin(gui_surface(c), c->font)) return;
    key_draw(key, is_text, key_caption(key, is_text), pressed ? c->bcolour : c->fcolour,
             pressed ? c->fcolour : c->bcolour);
    draw_end();
}

static void keyboard_release(void) {
    const GuiControl *c = gui_controls[gui_open_ref];
    // The number keys come back after one of the others, but for deleting more.
    if (c->type != kGuiTextbox && key_alt && key_down > 0
            && (key_down != KEY_DELETE_ALT || !*c->text)) {
        key_alt = false;
        keyboard_draw();
    } else if (key_down >= 0) {
        keyboard_draw_key(key_down, false);
    }
    key_down = -1;
}

/** After the keypad or list of a control: all others can be used again. */
static void gui_opened_is_over(void) {
    const int n = gui_open_ref;
    gui_controls[n]->state &= ~GUI_SELECTED;
    gui_open_ref = 0;
    gui_open_waits = false;
    gui_cover_all(false);
    gui_last_ref = n;
}

static void keyboard_close(bool cancel) {
    GuiControl *c = gui_controls[gui_open_ref];
    if (cancel) {
        strcpy(c->text, gui_open_text);
    } else if (c->type == kGuiNumberbox) {
        // As many decimals as were typed.
        int decimals = STR_AUTO_PRECISION;
        const char *point = strchr(c->text, '.');
        if (point && !strpbrk(c->text, "eE")) {
            const int typed = strlen(point + 1);
            if (typed >= 1 && typed <= 16) decimals = typed;
        }
        c->value = atof(c->text);
        memset(c->text, 0, STRINGSIZE);
        FloatToStr(c->text, c->value, 1, decimals, ' ');
    }
    keys_erase(c->type == kGuiTextbox);
    gui_opened_is_over();
}

/** Whether a number box takes a key of the "Alt" keypad now. */
static bool number_takes(int key, const char *text) {
    switch (key) {
        case 3: return !strchr(text, '.');
        case 4:
        case 5:
        case 11: return false;
        case 8: return !strchr(text, 'E');
        case 9:
        case 10: return *text != '\0';
        default: return true;
    }
}

static void keyboard_touch(void) {
    GuiControl *c = gui_controls[gui_open_ref];
    const bool is_text = c->type == kGuiTextbox;
    const int key = key_touched(is_text);
    if (key < 0 || (!is_text && key_alt && !number_takes(key, c->text))) return;
    key_down = key;

    if (key == 0 || (is_text && key == TEXT_KEY_SHIFT)) {
        if (key == 0) {
            key_alt = !key_alt;
            key_lower = false;
        } else {
            key_lower = !key_lower;
        }
        keyboard_draw();
        return;
    }
    keyboard_draw_key(key, true);
    if (is_text ? key == TEXT_KEY_CANCEL : key_alt && key == KEY_CANCEL_ALT) {
        keyboard_close(true);
        return;
    }
    if (key == (is_text ? TEXT_KEY_ENTER : KEY_ENTER)) {
        keyboard_close(false);
        return;
    }

    const size_t length = strlen(c->text);
    if (is_text ? key == TEXT_KEY_DELETE : key_alt && key == KEY_DELETE_ALT) {
        if (length) c->text[length - 1] = '\0';
    } else if (!is_text && key_alt && key == 10) {
        *c->text = '\0';
    } else if (length < MAXSTRLEN) {
        c->text[length] = is_text && key == TEXT_KEY_SPACE ? ' ' : *key_caption(key, is_text);
        c->text[length + 1] = '\0';
    }
    gui_draw(gui_open_ref);
}

// ---- The keypad of a format box ----

// Each place in a format is two characters: what can be typed, a digit for the highest one or a
// letter below, and what stands there before; text between brackets is copied. A letter at the
// end is its own place: A for AM or PM, N for N or S, E for E or W.

/** What has been typed: how far in the format and in the text it was before each key. */
static struct {
    int count;
    int format[STRINGSIZE];
    int text[STRINGSIZE];
    int at;      // in the format
    int length;  // of the text without what is still to be typed
} typed;

static const char *format_captions[NUMBER_KEYS];
static bool format_enabled[NUMBER_KEYS];

/** The keys that can be typed at 'what' after 'before'. */
static void format_choose_keys(char what, char before) {
    static const char *const DIGITS[NUMBER_KEYS] = { "<<<", "0", "Can", "1", "2", "3",
                                                     "4",   "5", "6",   "7", "8", "9" };
    memcpy(format_captions, DIGITS, sizeof(DIGITS));
    memset(format_enabled, 0, sizeof(format_enabled));
    format_enabled[0] = format_enabled[2] = true;

    const char *first = NULL, *second = NULL;
    bool zero = true;
    int highest = 0;
    switch (what) {
        case '+': first = "+"; second = "-"; break;
        case 'A': first = "AM"; second = "PM"; break;
        case 'N': first = "N"; second = "S"; break;
        case 'E': first = "E"; second = "W"; break;
        case 'M': zero = before != '0'; highest = zero ? 2 : 9; break;
        case 'D': zero = before != '0'; highest = before == '3' ? 1 : 9; break;
        case 'H': highest = before == '0' || before == '1' ? 9 : 3; break;
        case 'L': highest = before == '0' ? 9 : 7; break;
        default: highest = isdigit((unsigned char) what) ? what - '0' : 0; break;
    }
    if (first) {
        format_captions[10] = first;
        format_captions[7] = second;
        format_enabled[10] = format_enabled[7] = true;
    } else {
        format_enabled[1] = zero;
        for (int i = 0; i < highest; ++i) format_enabled[3 + i] = true;
    }
}

/** Copies what stands between brackets. */
static void format_copy_text(GuiControl *c) {
    while (c->format[typed.at] == '(') {
        typed.at++;
        while (c->format[typed.at] && c->format[typed.at] != ')') {
            if (typed.length < MAXSTRLEN) c->text[typed.length++] = c->format[typed.at];
            typed.at++;
        }
        if (c->format[typed.at]) typed.at++;
    }
    c->text[typed.length] = '\0';
}

/** Shows the text with the places that are still to be typed, the next one marked. */
static void format_draw_text(GuiControl *c) {
    int length = typed.length;
    const char *f = c->format + typed.at;
    if (*f) c->text[length++] = PLACE_MARK;
    while (*f && length < (int) sizeof(c->text) - 1) {
        if (*f == '(') {
            f++;
            while (*f && *f != ')' && length < (int) sizeof(c->text) - 1) c->text[length++] = *f++;
            if (*f) f++;
        } else if (f[1]) {
            c->text[length++] = f[1];
            f += 2;
        } else {
            c->text[length++] = *f++;
        }
    }
    c->text[length] = '\0';
    gui_draw(gui_open_ref);
    c->text[typed.length] = '\0';
}

static void format_draw_keys(int pressed) {
    GuiControl *c = gui_controls[gui_open_ref];
    format_choose_keys(c->format[typed.at], typed.length ? c->text[typed.length - 1] : '\0');
    if (!draw_begin(gui_surface(c), c->font)) return;
    const MmGraphicsColour dim = brighter(c->fcolour, DISABLED);
    for (int i = 0; i < NUMBER_KEYS; ++i) {
        key_draw(i, false, format_captions[i],
                 i == pressed ? c->bcolour : format_enabled[i] ? c->fcolour : dim,
                 i == pressed ? c->fcolour : c->bcolour);
    }
    draw_end();
}

static void format_open(void) {
    GuiControl *c = gui_controls[gui_open_ref];
    keys_erase(false);
    memset(&typed, 0, sizeof(typed));
    format_copy_text(c);
    format_draw_keys(-1);
    format_draw_text(c);
}

static void format_release(void) {
    if (key_down >= 0) format_draw_keys(-1);
    key_down = -1;
}

static void format_close(bool cancel) {
    GuiControl *c = gui_controls[gui_open_ref];
    if (cancel) strcpy(c->text, gui_open_text);
    keys_erase(false);
    gui_opened_is_over();
}

static void format_touch(void) {
    GuiControl *c = gui_controls[gui_open_ref];
    const int key = key_touched(false);
    if (key < 0 || !format_enabled[key] || (key == 0 && !typed.count)) return;
    if (key == 2) {
        format_close(true);
        return;
    }
    format_draw_keys(key);
    key_down = key;
    if (key == 0) {
        typed.count--;
        typed.at = typed.format[typed.count];
        typed.length = typed.text[typed.count];
        c->text[typed.length] = '\0';
    } else {
        const char *caption = format_captions[key];
        typed.format[typed.count] = typed.at;
        typed.text[typed.count++] = typed.length;
        while (*caption && typed.length < MAXSTRLEN) c->text[typed.length++] = *caption++;
        typed.at += c->format[typed.at + 1] ? 2 : 1;
        format_copy_text(c);
        if (!c->format[typed.at]) {
            format_close(false);
            return;
        }
    }
    format_draw_text(c);
}

// ---- The list of a list box ----

static int list_row_height(const GuiControl *c) {
    return max(c->y2 - c->y1, (int) font_height(c->font) + 2);
}

/** What the touch is on: an item, or LIST_... */
static int list_hit(const GuiControl *c) {
    const GuiList *l = &c->list;
    const int h = list_row_height(c);
    if (touch_x < l->x1 || touch_x > l->x2 || touch_y < l->y1 || touch_y > l->y2) {
        return LIST_OUTSIDE;
    }
    if (l->arrows && touch_y < l->y1 + h) return LIST_ARROW_UP;
    if (l->arrows && touch_y >= l->y2 - h) return LIST_ARROW_DOWN;
    const int row = (touch_y - l->y1) / h - l->arrows;
    const int item = l->top + max(0, min(l->rows - 1, row));
    return item < l->count ? item : LIST_OUTSIDE;
}

static void list_draw_arrow(const GuiControl *c, bool up, bool more) {
    const GuiList *l = &c->list;
    const int h = list_row_height(c);
    const int x = (l->x1 + l->x2) / 2;
    const int y1 = up ? l->y1 + 1 : l->y2 - h;
    const int y2 = up ? l->y1 + h : l->y2 - 1;
    const int tip = up ? l->y1 + h / 4 : l->y2 - h / 4;
    const int base = up ? l->y1 + h - h / 4 : l->y2 - h + h / 4;
    draw_box(l->x1 + 1, y1, l->x2 - 1, y2, 0, c->bcolour, c->bcolour, c->state);
    draw_triangle(x, tip, x - h / 3, base, x + h / 3, base,
                  more ? c->fcolour : brighter(c->fcolour, DISABLED), c->bcolour, c->state);
}

static void list_draw(int n) {
    const GuiControl *c = gui_controls[n];
    const GuiList *l = &c->list;
    if (!draw_begin(gui_surface(c), c->font)) return;
    const int h = list_row_height(c);
    const int w = font_width(graphics_font);
    const int marked = l->pending >= 0 ? l->pending : (int) c->value;
    draw_box(l->x1, l->y1, l->x2, l->y2, 1, c->fcolour, graphics_bcolour, c->state);
    for (int i = 0; i < l->rows; ++i) {
        const int item = l->top + i;
        const int y = l->y1 + (i + l->arrows) * h;
        const bool inverted = item == marked && item < l->count;
        const MmGraphicsColour fcolour = inverted ? c->bcolour : c->fcolour;
        const MmGraphicsColour bcolour = inverted ? c->fcolour : c->bcolour;
        char text[STRINGSIZE];
        list_item(l, item, l->x2 - l->x1 - w, text);
        draw_box(l->x1 + 1, y, l->x2 - 1, y + h, 0, bcolour, bcolour, c->state);
        draw_text(l->x1 + w / 2, y + h / 2, kAlignLeft, kAlignMiddle, kOrientNormal, fcolour,
                  bcolour, text, c->state);
    }
    if (l->arrows) {
        list_draw_arrow(c, true, l->top > 0);
        list_draw_arrow(c, false, l->top < l->count - l->rows);
    }
    draw_end();
}

/** Below its control, or above if there is more room. */
static void list_open(int n) {
    GuiControl *c = gui_controls[n];
    GuiList *l = &c->list;
    const MmSurface *s = gui_surface(c);
    if (!s) return;
    const int h = list_row_height(c);
    const int below = (s->height - c->y2) / h;
    const int above = c->y1 / h;
    const int fits = max(1, max(below, above));
    int rows = max(1, l->max_rows ? min(l->count, l->max_rows) : l->count);
    rows = min(rows, fits);
    l->arrows = l->count > rows;
    if (l->arrows && rows + 2 > fits) {
        // Without room for the arrows only what fits is shown.
        l->arrows = fits > 2;
        rows = l->arrows ? fits - 2 : fits;
    }
    l->rows = rows;
    const int height = (rows + (l->arrows ? 2 : 0)) * h;
    l->x1 = c->x1;
    l->x2 = c->x2;
    l->y1 = below >= above ? c->y2 : max(0, c->y1 - height);
    l->y2 = min(s->height, below >= above ? c->y2 + height : c->y1);
    const int item = max(0, (int) c->value);
    if (item < l->top) l->top = item;
    if (item >= l->top + rows) l->top = item - rows + 1;
    l->top = max(0, min(l->count - rows, l->top));
    l->pending = LIST_OPENING;
    list_draw(n);
}

static void list_close(int n) {
    GuiControl *c = gui_controls[n];
    const GuiList *l = &c->list;
    if (!gui_open_waits && draw_begin(gui_surface(c), c->font)) {
        draw_box(l->x1, l->y1, l->x2, l->y2, 0, RGB_BLACK, graphics_bcolour, 0);
        draw_end();
    }
    c->list.pending = LIST_NOTHING;
    list_repeats = false;
    gui_opened_is_over();
}

static void list_touch(int n) {
    GuiList *l = &gui_controls[n]->list;
    const int hit = list_hit(gui_controls[n]);
    list_repeats = false;
    if (hit == LIST_OUTSIDE) {
        list_close(n);
        return;
    }
    if (hit >= 0) {
        l->pending = hit;
    } else {
        const int top = l->top + (hit == LIST_ARROW_UP ? -1 : 1);
        l->pending = LIST_ARROW;
        if (top < 0 || top > l->count - l->rows) return;
        l->top = top;
        list_repeats = true;
    }
    list_draw(n);
}

static void list_release(int n) {
    GuiControl *c = gui_controls[n];
    list_repeats = false;
    if (c->list.pending >= 0) {
        c->value = c->list.pending;
        list_close(n);
    } else {
        c->list.pending = LIST_NOTHING;
        list_draw(n);
    }
}

void gui_cancel(void) {
    const GuiControl *c = gui_control(gui_open_ref);
    if (!c) return;
    if (c->type == kGuiListbox) {
        list_close(gui_open_ref);
    } else if (c->type == kGuiFormatbox) {
        format_close(true);
    } else {
        keyboard_close(true);
    }
}

void gui_forget_array(const char *memory, size_t bytes) {
    for (int n = 1; n <= gui_highest; ++n) {
        GuiControl *c = gui_controls[n];
        if (!c || c->type != kGuiListbox || c->list.items < memory || c->list.items >= memory + bytes) continue;
        c->list.items = NULL;
        c->list.count = 0;
        if (n == gui_open_ref) gui_cancel();
    }
}

void gui_find_items(GuiList *list) {
    int i;
    if (list->items || FAILED(vartbl_find(list->name, 0, &i, NULL))) return;
    const struct s_vartbl *var = &vartbl[i];
    if (!(var->type & T_STR) || !var->dims[0] || var->dims[1] || !var->val.s) return;
    list->items = var->val.s;
    list->stride = var->size + 1;
    list->count = DimUpper(var->dims[0]) - mmb_options.base + 1;
}

// ---- What a press does ----

/** A slider's value from where the touch is. */
static void slider_follow(int n) {
    GuiControl *c = gui_controls[n];
    const int w = c->x2 - c->x1, h = c->y2 - c->y1;
    const bool across = w >= h;
    const int thick = across ? h : w;
    const int first = (across ? c->x1 : c->y1) + thick / 2;
    const int last = max(first + 1, (across ? c->x2 : c->y2) - thick / 2);
    MMFLOAT part = (MMFLOAT) (across ? touch_x - first : last - touch_y) / (last - first);
    part = part < 0 ? 0 : part > 1 ? 1 : part;
    MMFLOAT value = c->min + part * (c->max - c->min);
    if (c->inc > 0) value = c->min + floor((value - c->min) / c->inc + 0.5) * c->inc;
    value = value > c->max ? c->max : value < c->min ? c->min : value;
    gui_ref = n;
    if (value == c->value) return;
    c->value = value;
    gui_draw(n);
}

/** One step of a spin box; false if it has none in that direction. */
static bool spinbox_step(GuiControl *c) {
    const int h = c->y2 - c->y1;
    const bool up = touch_x > c->x2 - h;
    if (!up && touch_x >= c->x1 + h) return false;
    if (c->state & (up ? GUI_SPIN_DOWN : GUI_SPIN_UP)) return false;
    const MMFLOAT value = c->value + (up ? c->inc : -c->inc);
    if (up ? value > c->max : value < c->min) {
        touch_repeat_ms = 0;
    } else {
        c->state |= up ? GUI_SPIN_UP : GUI_SPIN_DOWN;
        c->value = value < c->inc && value > -c->inc ? 0 : value;
        touch_repeat_ms = touch_repeat_ms ? 100 : 500;
    }
    return true;
}

static void open_now(void) {
    const GuiType type = gui_controls[gui_open_ref]->type;
    gui_open_waits = false;
    const MmSurface *s = gui_surface(gui_controls[gui_open_ref]);
    gui_open_on = s ? s->id : GRAPHICS_NONE;
    gui_open_back = graphics_bcolour;
    if (type == kGuiListbox) {
        list_open(gui_open_ref);
    } else if (type == kGuiFormatbox) {
        format_open();
    } else {
        keyboard_open();
    }
}

/** The keypad or list of a control, after the routine for the press if there is one. */
static void gui_open(int n) {
    GuiControl *c = gui_controls[n];
    gui_ref = gui_open_ref = n;
    if (c->type != kGuiListbox) {
        if (c->type == kGuiNumberbox && strncmp(c->text, "##", 2) != 0) gui_number_to_text(c);
        snprintf(gui_open_text, sizeof(gui_open_text), "%.*s", MAXSTRLEN, c->text);
        *c->text = '\0';
        c->state |= GUI_SELECTED;
        key_down = -1;
        key_alt = key_lower = false;
    }
    gui_cover_all(true);
    gui_draw(n);
    if (interrupt_pending(kInterruptGuiDown)) {
        gui_open_waits = true;
    } else {
        open_now();
    }
}

bool gui_is_mouse_on(const MmSurface *surface) {
    if (mmb_features.graphics_type != kGraphicsTypeMmb4l) return true;
    const MmSurface *screen = mouse_screen();
    return surface && screen && (surface->type != kGraphicsWindow || surface == screen);
}

/** Whether the press is in the window of a control. */
static bool is_in_window(const GuiControl *c) {
    return gui_is_mouse_on(gui_surface(c));
}

/** A press in another window is beside the keypad or the list. */
static void touch_open_control(void) {
    if (!is_in_window(gui_controls[gui_open_ref])) touch_x = touch_y = -1;
}

static bool can_be_touched(int n) {
    return gui_is_on_page(n)
            && !(gui_controls[n]->state & (GUI_DISABLED | GUI_COVERED | GUI_HIDDEN));
}

/** The control pressed: the first at that place that takes a press. */
static int gui_find_touched(void) {
    for (int n = 1; n <= gui_highest; ++n) {
        const GuiControl *c = gui_controls[n];
        if (c && c->type != kGuiFrame && c->type != kGuiCaption && touch_x >= c->x1
                && touch_y >= c->y1 && touch_x <= c->x2 && touch_y <= c->y2 && can_be_touched(n)
                && is_in_window(c)) {
            return n;
        }
    }
    return 0;
}

static void gui_press_control(int n) {
    GuiControl *c = gui_controls[n];
    int x1, x2;
    switch (c->type) {
        case kGuiSwitch:
            switch_active(c, &x1, &x2);
            if (touch_x < x1 || touch_x > x2) return;
            c->value = !c->value;
            break;
        case kGuiButton:
        case kGuiRadio:
        case kGuiArea:
            c->value = 1;
            break;
        case kGuiCheckbox:
            c->value = !c->value;
            break;
        case kGuiSpinbox:
            if (!spinbox_step(c)) return;
            break;
        case kGuiSlider:
            touch_repeat_ms = 50;
            slider_ref = n;
            slider_follow(n);
            return;
        case kGuiListbox:
            gui_find_items(&c->list);
            if (c->list.count > 0) gui_open(n);
            return;
        case kGuiNumberbox:
        case kGuiTextbox:
        case kGuiFormatbox:
            gui_open(n);
            return;
        default:
            // A LED, a display box and a gauge only say that they are touched.
            gui_ref = n;
            return;
    }
    gui_ref = n;
    gui_draw(n);
}

/** A press, or one that is held and repeats. */
static void gui_press(bool again) {
    const bool sliding = again && slider_ref && can_be_touched(slider_ref);
    gui_ref = gui_last_ref = 0;
    if (gui_open_ref) {
        touch_open_control();
        const GuiType type = gui_controls[gui_open_ref]->type;
        if (type == kGuiListbox) {
            list_touch(gui_open_ref);
            touch_repeat_ms = !list_repeats ? 0 : again ? 100 : 500;
        } else if (type == kGuiFormatbox) {
            format_touch();
        } else {
            keyboard_touch();
        }
        return;
    }
    if (!again) touch_repeat_ms = 0;
    interrupt_fire(kInterruptGuiDown);
    if (sliding) {
        slider_follow(slider_ref);
        return;
    }
    slider_ref = 0;
    const int n = gui_find_touched();
    if (n) gui_press_control(n);
    if (n != gui_ref) touch_repeat_ms = 0;
}

static void gui_release(void) {
    slider_ref = 0;
    touch_repeat_ms = 0;
    if (gui_open_ref) {
        touch_open_control();
        const GuiType type = gui_controls[gui_open_ref]->type;
        if (type == kGuiListbox) {
            list_release(gui_open_ref);
            if (!gui_open_ref) interrupt_fire(kInterruptGuiUp);  // an item is chosen
        } else if (type == kGuiFormatbox) {
            format_release();
        } else {
            keyboard_release();
        }
        return;
    }
    interrupt_fire(kInterruptGuiUp);
    const int n = gui_ref;
    gui_ref = 0;
    if (!n || !can_be_touched(n)) return;
    gui_last_ref = n;
    GuiControl *c = gui_controls[n];
    if (c->type == kGuiButton || c->type == kGuiArea) c->value = 0;
    c->state &= ~(GUI_SPIN_UP | GUI_SPIN_DOWN);
    if (c->type == kGuiButton || c->type == kGuiSpinbox) gui_draw(n);
}

static void gui_leds_off(uint32_t now) {
    for (int n = 1; n <= gui_highest; ++n) {
        GuiControl *c = gui_controls[n];
        if (!c || !c->flashing || (int32_t) (now - c->off_ms) < 0) continue;
        c->flashing = false;
        c->value = 0;
        gui_update(n);
    }
}

/** After each statement, in a PAUSE and while a line is typed. */
static void gui_task(void) {
    if (thread_current) return;  // the main program's screen
    const uint32_t now = SDL_GetTicks();
    static uint32_t leds_ms = 0;
    if (now != leds_ms) gui_leds_off(now);
    leds_ms = now;

    // Its window has been destroyed, and no key could be pressed any more.
    if (gui_open_ref && mmb_features.graphics_type == kGraphicsTypeMmb4l
            && !gui_surface(gui_controls[gui_open_ref])) {
        gui_cancel();
    }
    if (gui_open_waits) {
        if (interrupt_running() || interrupt_pending(kInterruptGuiDown)) return;
        open_now();
    }
    PointerTouch touch;
    if (pointer_next_touch(&touch)) {
        touch_ms = now;
        touch_x = touch.x;
        touch_y = touch.y;
        if (touch.down) {
            gui_press(false);
        } else {
            gui_release();
        }
    } else if (touch_repeat_ms && now - touch_ms >= touch_repeat_ms
            && pointer_touch_position(&touch_x, &touch_y)) {
        touch_ms = now;
        gui_press(true);
    }
}

// ---- MSGBOX ----

static void message_draw_button(const GuiMessage *m, int i, bool up) {
    const int h = font_height(graphics_font);
    const int shift = up ? 0 : CAPTION_SHIFT;
    draw_button_face(m->button_x[i], m->button_y1, m->button_x[i] + m->button_width, m->button_y2,
                     up, graphics_fcolour, 0);
    draw_centred(m->button_x[i] + m->button_width / 2 + shift, m->button_y1 + h + shift,
                 graphics_bcolour, graphics_fcolour, m->buttons[i], 0);
}

MmResult gui_message_draw(GuiMessage *m) {
    MmSurface *s = graphics_current;
    if (!s) return kGraphicsInvalidWriteSurface;
    if (!gui_open_waits) gui_cancel();  // the message would lie over an open keypad or list
    gui_cover_all(true);
    const int w = font_width(graphics_font), h = font_height(graphics_font);
    size_t longest = 0, button = 0;
    for (int i = 0; i < m->num_lines; ++i) longest = max(longest, strlen(m->lines[i]));
    for (int i = 0; i < m->num_buttons; ++i) button = max(button, strlen(m->buttons[i]));
    m->button_width = (int) (button + 2) * w;
    const int buttons = m->button_width * m->num_buttons + (m->num_buttons - 1) * 2 * w;
    const int width = max((int) longest * w, buttons) + 4 * w;
    const int half = (5 + m->num_lines) * h / 2 + h / 4;
    m->x1 = s->width / 2 - width / 2;
    m->x2 = s->width / 2 + width / 2;
    m->y1 = s->height / 2 - half;
    m->y2 = s->height / 2 + half;
    m->button_y1 = m->y2 - h * 3;
    m->button_y2 = m->y2 - h;
    for (int i = 0; i < m->num_buttons; ++i) {
        m->button_x[i] = s->width / 2 - buttons / 2 + (m->button_width + 2 * w) * i;
    }

    if (!draw_begin(s, graphics_font)) return kGraphicsInvalidWriteSurface;
    draw_rbox(m->x1, m->y1, m->x2, m->y2, 25, graphics_fcolour, graphics_bcolour, 0);
    for (int i = 0; i < m->num_lines; ++i) {
        draw_text(s->width / 2, m->y1 + h + h * i, kAlignCenter, kAlignTop, kOrientNormal,
                  graphics_fcolour, graphics_bcolour, m->lines[i], 0);
    }
    for (int i = 0; i < m->num_buttons; ++i) message_draw_button(m, i, true);
    draw_end();
    return kOk;
}

void gui_message_press(const GuiMessage *message, int button) {
    if (!draw_begin(graphics_current, graphics_font)) return;
    message_draw_button(message, button, false);
    draw_end();
}

void gui_message_erase(const GuiMessage *m) {
    if (draw_begin(graphics_current, graphics_font)) {
        draw_rbox(m->x1, m->y1, m->x2, m->y2, 25, graphics_bcolour, graphics_bcolour, 0);
        draw_end();
    }
    gui_cover_all(false);
    if (gui_open_ref) gui_cover_all(true);  // a keypad opens after this interrupt routine
}
