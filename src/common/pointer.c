/*-*****************************************************************************

MMBasic for Linux (MMB4L)

pointer.c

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

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "cstring.h"
#include "error.h"
#include "mmb4l.h"
#include "mmgetline.h"
#include "mouse.h"
#include "path.h"
#include "pointer.h"
#include "screen_keyboard.h"
#include "streamio.h"
#include "utility.h"

typedef struct {
    int width;
    int height;
    int hot_x;  // the active point
    int hot_y;
    const char *const *rows;  // a space is not drawn, NULL for the loaded one
} PointerShape;

static const char *const POINTER_ARROW_ROWS[] = {
    "7            ",
    "77           ",
    "7 7          ",
    "7  7         ",
    "7   7        ",
    "7    7       ",
    "7     7      ",
    "7      7     ",
    "7       7    ",
    "7        7   ",
    "7         7  ",
    "7          7 ",
    "7      777777",
    "7   7  7     ",
    "7  77  7     ",
    "7 7  7  7    ",
    "77   7  7    ",
    "      7  7   ",
    "      7777   ",
};

static const char *const POINTER_CROSS_ROWS[] = {
    "       7       ",
    "       7       ",
    "       7       ",
    "       7       ",
    "       7       ",
    "       7       ",
    "       7       ",
    "777777777777777",
    "       7       ",
    "       7       ",
    "       7       ",
    "       7       ",
    "       7       ",
    "       7       ",
    "       7       ",
};

static PointerShape pointer_shapes[] = {
    { 13, 19, 0, 0, POINTER_ARROW_ROWS },
    { 15, 15, 7, 7, POINTER_CROSS_ROWS },
    { 0, 0, 0, 0, NULL },
};

/** GUI CURSOR LOAD's pixels, 0 where nothing is drawn. */
static uint32_t *pointer_pixels = NULL;

static struct {
    bool on;
    bool hidden;
    bool linked;
    bool by_program;  // turned on by a program, not at the prompt
    int shape;
    MmSurfaceId window;  // where it was turned on; with a link it is where the mouse is
    int x;
    int y;
    MmGraphicsColour colour;
} pointer = { .window = GRAPHICS_NONE, .colour = RGB_WHITE };

/** What the window shows, and whether the computer's own pointer is hidden for it. */
static struct {
    bool visible;
    bool stale;  // another shape or colour at the same place
    MmSurfaceId window;
    int x;
    int y;
    bool system_hidden;
} pointer_shown = { 0 };

PointerEvents pointer_events = { .last_x = -1, .last_y = -1 };

static bool pointer_clicked = false;  // GUI CLICK's button

// The gestures as on the PicoMite (graphics/Pointer.c), in milliseconds and pixels.
#define TAP_MAX_MS         250
#define HOLD_MIN_MS        500
#define STILL_MAX          15
#define DOUBLE_TAP_MS      500
#define DOUBLE_TAP_RADIUS  30
#define SWIPE_MAX_MS       600
#define TWO_TAP_MAX_MS     300
#define ROTATE_MIN_RAD     0.26

static struct {
    bool down;
    bool emulated;
    bool held;  // reported as held, so it is no tap and no swipe
    int x;
    int y;
    uint32_t ms;
    bool tapped;  // a tap before, for the double tap
    int tap_x;
    int tap_y;
    uint32_t tap_ms;
} pointer_press = { 0 };

static struct {
    bool active;
    uint32_t ms;
    MouseFinger start[2];
} pointer_pinch = { 0 };

/** What the GUI controls have not seen yet, the oldest first. */
#define MAX_TOUCHES  32
static PointerTouch pointer_touches[MAX_TOUCHES];
static int pointer_num_touches = 0;

static void pointer_add_touch(bool down, int x, int y) {
    if (screen_keyboard_touch(down, x, y)) return;
    if (pointer_num_touches == MAX_TOUCHES) {
        // Nobody takes them: a press goes with its release.
        pointer_num_touches -= 2;
        memmove(pointer_touches, pointer_touches + 2, pointer_num_touches * sizeof(PointerTouch));
    }
    pointer_touches[pointer_num_touches++] = (PointerTouch) { down, x, y };
}

void pointer_reset(void) {
    pointer_off();
    pointer.shape = POINTER_ARROW;
    pointer.x = 0;
    pointer.y = 0;
    pointer.colour = RGB_WHITE;
    free(pointer_pixels);
    pointer_pixels = NULL;
    pointer_clicked = false;
    pointer_num_touches = 0;
    memset(&pointer_press, 0, sizeof(pointer_press));
    // A button held since the program before is not a press of this one.
    pointer_press.down = pointer_is_down();
    pointer_press.held = pointer_press.down;
    memset(&pointer_pinch, 0, sizeof(pointer_pinch));
    pointer_events = (PointerEvents) { .last_x = -1, .last_y = -1 };
}

void pointer_program_end(void) {
    if (pointer.by_program) pointer_off();
    if (pointer_clicked) pointer_click(false);
}

void pointer_mode_changed(int width, int height) {
    if (mmb_features.has_cmd_page) {
        pointer_off();
        pointer.x = width / 2;
        pointer.y = height / 2;
    } else {
        pointer.x = min(pointer.x, width - 1);
        pointer.y = min(pointer.y, height - 1);
    }
}

int pointer_shape(void) {
    return pointer.shape;
}

bool pointer_is_loaded(void) {
    return pointer_pixels != NULL;
}

bool pointer_is_on(void) {
    return pointer.on;
}

MmSurface *pointer_screen(void) {
    if (pointer.linked) return mouse_screen();
    if (pointer.on && graphics_surface_exists(pointer.window)
            && graphics_surfaces[pointer.window].type == kGraphicsWindow) {
        return &graphics_surfaces[pointer.window];
    }
    return mouse_write_screen();
}

void pointer_on(int shape, int x, int y) {
    const MmSurface *screen = mouse_write_screen();
    pointer.window = screen ? screen->id : GRAPHICS_NONE;
    pointer.on = true;
    pointer.hidden = false;
    pointer.by_program = CurrentLinePtr != NULL;
    pointer.shape = shape;
    pointer.x = x;
    pointer.y = y;
    pointer_shown.stale = true;
}

void pointer_off(void) {
    // The point stays where the pointer was seen last.
    pointer_position(&pointer.x, &pointer.y);
    pointer.on = false;
    pointer.hidden = false;
    pointer.linked = false;
    pointer.by_program = false;
}

void pointer_hide(bool hide) {
    if (pointer.on) pointer.hidden = hide;
}

void pointer_colour(MmGraphicsColour colour) {
    pointer.colour = colour;
    pointer_shown.stale = true;
}

void pointer_link(bool link) {
    const MmSurface *screen = pointer_screen();
    pointer_position(&pointer.x, &pointer.y);
    pointer.linked = link;
    if (screen) pointer.window = screen->id;
    if (link && (mouse_state.x != pointer.x || mouse_state.y != pointer.y
                 || screen != mouse_screen())) {
        mouse_move_to(screen, pointer.x, pointer.y);
    }
}

void pointer_move_to(int x, int y) {
    pointer.x = x;
    pointer.y = y;
    if (pointer.linked) mouse_move_to(mouse_screen(), x, y);
}

void pointer_position(int *x, int *y) {
    *x = pointer.linked ? mouse_state.x : pointer.x;
    *y = pointer.linked ? mouse_state.y : pointer.y;
}

/** The colour of a pixel in a cursor file, 0 for none: those of the CMM2's GUI CURSOR LOAD. */
static uint32_t pointer_file_colour(char c) {
    static const uint32_t colours[] = {
        RGB_NOTBLACK, RGB_BLUE,     RGB_GREEN, RGB_CYAN,   RGB_RED,  RGB_MAGENTA,
        RGB_YELLOW,   RGB_WHITE,    RGB_LITEGRAY, RGB_GRAY, RGB_ORANGE, RGB_PINK,
        RGB_GOLD,     RGB_SALMON,   RGB_BEIGE, RGB_BROWN,
    };
    if (c >= '0' && c <= '9') return colours[c - '0'];
    if (c >= 'A' && c <= 'F') return colours[c - 'A' + 10];
    if (c >= 'a' && c <= 'f') return colours[c - 'a' + 10];
    return 0;
}

MmResult pointer_load(const char *filename) {
    // The CMM2 adds ".CUR" to the name, the PicoMite ".SPR".
    char path[STRINGSIZE];
    ON_FAILURE_RETURN(path_try_extension(filename, ".cur", path, STRINGSIZE));
    if (!path_exists(path)) ON_FAILURE_RETURN(path_try_extension(filename, ".spr", path, STRINGSIZE));
    const int fnbr = streamio_find_free();
    ON_FAILURE_RETURN(streamio_open(path, "r", fnbr));

    char buf[STRINGSIZE] = { 0 };
    do {
        MMgetline(fnbr, buf);
    } while (*buf == '\'' && !streamio_eof(fnbr));
    for (char *p = buf; *p; ++p) {
        if (*p == ',') *p = ' ';
    }
    PointerShape shape = { 0 };
    const int count = sscanf(buf, "%d %d %d %d", &shape.width, &shape.height, &shape.hot_x,
                             &shape.hot_y);
    if (count != 4 || shape.width < 1 || shape.width > MAXSTRLEN || shape.height < 1
            || shape.height > MAXSTRLEN || shape.hot_x < 0 || shape.hot_x > MAXSTRLEN
            || shape.hot_y < 0 || shape.hot_y > MAXSTRLEN) {
        (void) streamio_close(fnbr);
        return mmresult_ex(kError, "Invalid cursor file");
    }

    uint32_t *pixels = calloc((size_t) shape.width * shape.height, sizeof(uint32_t));
    if (!pixels) {
        (void) streamio_close(fnbr);
        return kOutOfMemory;
    }
    for (int y = 0; y < shape.height && !streamio_eof(fnbr); ++y) {
        do {
            MMgetline(fnbr, buf);
        } while (*buf == '\'' && !streamio_eof(fnbr));
        if (*buf == '\'') break;
        for (int x = 0; x < shape.width && buf[x]; ++x) {
            pixels[y * shape.width + x] = pointer_file_colour(buf[x]);
        }
    }
    free(pointer_pixels);
    pointer_pixels = pixels;
    pointer_shapes[POINTER_LOADED] = shape;
    pointer.shape = POINTER_LOADED;
    pointer_shown.stale = true;
    return streamio_close(fnbr);
}

void pointer_click(bool down) {
    pointer_clicked = down;
    pointer_update();
}

bool pointer_is_down(void) {
    return pointer_clicked || (mouse_state.buttons & MOUSE_BUTTON_LEFT);
}

bool pointer_is_emulated(void) {
    return pointer_press.emulated;
}

/** Where the press is: the mouse, or GUI CLICK at the pointer's active point. */
static void pointer_press_position(int *x, int *y) {
    if (pointer_press.emulated) {
        pointer_position(x, y);
    } else {
        *x = mouse_state.x;
        *y = mouse_state.y;
    }
}

bool pointer_touch_position(int *x, int *y) {
    pointer_press_position(x, y);
    return pointer_press.down;
}

bool pointer_next_touch(PointerTouch *touch) {
    if (!pointer_num_touches) return false;
    *touch = pointer_touches[0];
    pointer_num_touches--;
    memmove(pointer_touches, pointer_touches + 1, pointer_num_touches * sizeof(PointerTouch));
    return true;
}

void pointer_forget_touches(void) {
    pointer_num_touches = 0;
}

static bool is_still(int dx, int dy, int limit) {
    return abs(dx) <= limit && abs(dy) <= limit;
}

/** The end of a press: a swipe, a hold, a tap or the second one of a double tap. */
static void pointer_released(int x, int y, uint32_t now) {
    pointer_events.last_x = x;
    pointer_events.last_y = y;
    if (pointer_press.held) return;

    const uint32_t ms = now - pointer_press.ms;
    const int dx = x - pointer_press.x;
    const int dy = y - pointer_press.y;
    const MmSurface *screen = mouse_screen();
    const int swipe = max(30, screen ? min(screen->width, screen->height) / 6 : 40);
    if (!is_still(dx, dy, swipe - 1) && ms <= SWIPE_MAX_MS) {
        pointer_events.swipe = abs(dx) > abs(dy) ? (dx > 0 ? 2 : 1) : (dy > 0 ? 4 : 3);
    } else if (!is_still(dx, dy, STILL_MAX)) {
        // A slow drag.
    } else if (ms >= HOLD_MIN_MS) {
        pointer_events.hold = true;
    } else if (ms <= TAP_MAX_MS) {
        if (pointer_press.tapped && now - pointer_press.tap_ms <= DOUBLE_TAP_MS
                && is_still(pointer_press.x - pointer_press.tap_x,
                            pointer_press.y - pointer_press.tap_y, DOUBLE_TAP_RADIUS)) {
            pointer_events.double_tap = true;
            pointer_press.tapped = false;
        } else {
            pointer_events.tap = true;
            pointer_press.tapped = true;
            pointer_press.tap_x = pointer_press.x;
            pointer_press.tap_y = pointer_press.y;
            pointer_press.tap_ms = now;
        }
    }
}

void pointer_update(void) {
    screen_keyboard_poll();
    const bool down = pointer_is_down();
    if (!down && !pointer_press.down) return;
    const uint32_t now = SDL_GetTicks();
    int x, y;
    if (down && !pointer_press.down) {
        pointer_press.down = true;
        pointer_press.emulated = !(mouse_state.buttons & MOUSE_BUTTON_LEFT);
        pointer_press.held = false;
        pointer_press.ms = now;
        pointer_press_position(&pointer_press.x, &pointer_press.y);
        pointer_add_touch(true, pointer_press.x, pointer_press.y);
        pointer_events.swipe = 0;
    } else if (down) {
        pointer_press_position(&x, &y);
        if (!pointer_press.held && now - pointer_press.ms >= HOLD_MIN_MS
                && is_still(x - pointer_press.x, y - pointer_press.y, STILL_MAX)) {
            pointer_press.held = true;
            pointer_events.hold = true;
        }
    } else {
        pointer_press_position(&x, &y);
        pointer_press.down = false;
        pointer_add_touch(false, x, y);
        pointer_released(x, y, now);
    }
}

void pointer_fingers_changed(void) {
    if (!mouse_fingers[0].down || !mouse_fingers[1].down) {
        pointer_pinch.active = false;
        return;
    }
    if (pointer_pinch.active) return;
    pointer_pinch.active = true;
    pointer_pinch.ms = SDL_GetTicks();
    memcpy(pointer_pinch.start, mouse_fingers, sizeof(pointer_pinch.start));
    pointer_events.pinch = 0;
    pointer_events.rotate = 0;
    pointer_events.two_tap = false;
}

void pointer_fingers_lifting(int finger) {
    if (finger > 1 || !pointer_pinch.active) return;
    const MouseFinger *a = pointer_pinch.start;
    const MouseFinger *b = mouse_fingers;
    const double x0 = a[1].x - a[0].x, y0 = a[1].y - a[0].y;
    const double x1 = b[1].x - b[0].x, y1 = b[1].y - b[0].y;
    const double before = x0 * x0 + y0 * y0;
    const double after = x1 * x1 + y1 * y1;
    const double angle = atan2(x0 * y1 - y0 * x1, x0 * x1 + y0 * y1);
    if (before <= 0) return;
    if (fabs(after - before) >= 900 && after > before * 1.69) {
        pointer_events.pinch = 1;
    } else if (fabs(after - before) >= 900 && before > after * 1.69) {
        pointer_events.pinch = 2;
    } else if (fabs(angle) > ROTATE_MIN_RAD) {
        pointer_events.rotate = angle > 0 ? 1 : 2;
    } else if (SDL_GetTicks() - pointer_pinch.ms <= TWO_TAP_MAX_MS
            && is_still(b[0].x - a[0].x, b[0].y - a[0].y, STILL_MAX)
            && is_still(b[1].x - a[1].x, b[1].y - a[1].y, STILL_MAX)) {
        pointer_events.two_tap = true;
    }
}

void pointer_refresh(void) {
    pointer_update();
    if (!pointer.on && !pointer_shown.visible && !pointer_shown.system_hidden) return;

    const MmSurface *screen = pointer_screen();
    const bool visible = pointer.on && !pointer.hidden && screen;
    const MmSurfaceId window = screen ? screen->id : GRAPHICS_NONE;
    int x, y;
    pointer_position(&x, &y);
    if (visible != pointer_shown.visible
            || (visible && (pointer_shown.stale || x != pointer_shown.x || y != pointer_shown.y
                            || window != pointer_shown.window))) {
        if (pointer_shown.visible && window != pointer_shown.window) {
            graphics_window_redraw(pointer_shown.window);
        }
        pointer_shown.visible = visible;
        pointer_shown.stale = false;
        pointer_shown.window = window;
        pointer_shown.x = x;
        pointer_shown.y = y;
        graphics_window_redraw(window);
    }

    const bool hide_system = visible && pointer.linked;
    if (hide_system != pointer_shown.system_hidden) {
        SDL_ShowCursor(hide_system ? SDL_DISABLE : SDL_ENABLE);
        pointer_shown.system_hidden = hide_system;
    }
}

/** The colour of the pointer's pixel, 0 where nothing is drawn. */
static inline uint32_t pointer_pixel(const PointerShape *shape, int x, int y) {
    if (!shape->rows) return pointer_pixels[y * shape->width + x];
    return shape->rows[y][x] == ' ' ? 0 : (uint32_t) pointer.colour | 0xFF000000;
}

void pointer_render(const MmSurface *window) {
    if (!pointer_shown.visible || window->id != pointer_shown.window) return;
    const PointerShape *shape = &pointer_shapes[pointer.shape];
    if (!shape->rows && !pointer_pixels) return;
    SDL_Renderer *renderer = (SDL_Renderer *) window->renderer;
    int output_w = 0, output_h = 0;
    SDL_GetRendererOutputSize(renderer, &output_w, &output_h);
    const int left = pointer_shown.x - shape->hot_x;
    const int top = pointer_shown.y - shape->hot_y;

    for (int y = 0; y < shape->height; ++y) {
        const int y0 = (top + y) * output_h / window->height;
        const int y1 = (top + y + 1) * output_h / window->height;
        if (top + y < 0 || top + y >= window->height) continue;
        for (int x = 0, next; x < shape->width; x = next) {
            const uint32_t colour = pointer_pixel(shape, x, y);
            next = x + 1;
            while (next < shape->width && pointer_pixel(shape, next, y) == colour) next++;
            const int first = max(0, left + x);
            const int last = min(window->width, left + next);
            if (!colour || first >= last) continue;
            const int x0 = first * output_w / window->width;
            const int x1 = last * output_w / window->width;
            // In a window smaller than its pixels one of them can be less than a point.
            const SDL_Rect rect = { x0, y0, max(1, x1 - x0), max(1, y1 - y0) };
            SDL_SetRenderDrawColor(renderer, (colour >> 16) & 0xFF, (colour >> 8) & 0xFF,
                                   colour & 0xFF, SDL_ALPHA_OPAQUE);
            SDL_RenderFillRect(renderer, &rect);
        }
    }
}
