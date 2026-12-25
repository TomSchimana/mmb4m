/*-*****************************************************************************

MMBasic for Linux (MMB4L)

mouse.c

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

#include <SDL.h>

#include "interrupt.h"
#include "mouse.h"
#include "pointer.h"
#include "utility.h"

#define DOUBLE_CLICK_MS  500

MouseState mouse_state = { .window = GRAPHICS_NONE };
MouseFinger mouse_fingers[MOUSE_MAX_FINGERS];
static int64_t mouse_finger_ids[MOUSE_MAX_FINGERS];

// A double click is a press, a release and a press, each within 500 ms of the one before.
static enum { kIdle, kPressed, kReleased, kDoubled } mouse_click = kIdle;
static uint32_t mouse_click_ms = 0;
static bool mouse_doubled = false;

/** Where mouse_move_to() has put the computer's pointer, in the units of its window. */
static struct {
    bool pending;
    int x;
    int y;
} mouse_warp = { 0 };

void mouse_reset(void) {
    mouse_state.wheel = 0;
    mouse_click = kIdle;
    mouse_doubled = false;
}

MmSurface *mouse_screen(void) {
    if (graphics_surface_exists(mouse_state.window)
            && graphics_surfaces[mouse_state.window].type == kGraphicsWindow) {
        return &graphics_surfaces[mouse_state.window];
    }
    if (graphics_current && graphics_current->type == kGraphicsWindow) return graphics_current;
    for (MmSurfaceId id = 0; id <= GRAPHICS_MAX_ID; ++id) {
        if (graphics_surfaces[id].type == kGraphicsWindow) return &graphics_surfaces[id];
    }
    return NULL;
}

MmSurface *mouse_write_screen(void) {
    if (graphics_current && graphics_current->type == kGraphicsWindow) return graphics_current;
    return mouse_screen();
}

void mouse_set_point(const MmSurface *screen, int x, int y) {
    // Where the mouse was before no longer counts, nor a warp there that is still to be reported.
    SDL_FlushEvent(SDL_MOUSEMOTION);
    mouse_warp.pending = false;
    if (screen) mouse_state.window = screen->id;
    mouse_state.x = x;
    mouse_state.y = y;
}

void mouse_move_to(const MmSurface *screen, int x, int y) {
    mouse_set_point(screen, x, y);
    if (!screen || SDL_GetMouseFocus() != (SDL_Window *) screen->window) return;
    int w = 0, h = 0;
    SDL_GetWindowSize((SDL_Window *) screen->window, &w, &h);
    mouse_warp.x = (2 * x + 1) * w / (2 * screen->width);
    mouse_warp.y = (2 * y + 1) * h / (2 * screen->height);
    mouse_warp.pending = true;
    SDL_WarpMouseInWindow((SDL_Window *) screen->window, mouse_warp.x, mouse_warp.y);
}

void mouse_centre(int width, int height) {
    mouse_state.x = width / 2;
    mouse_state.y = height / 2;
}

bool mouse_double_click(void) {
    const bool doubled = mouse_doubled && SDL_GetTicks() - mouse_click_ms <= DOUBLE_CLICK_MS;
    mouse_doubled = false;
    return doubled;
}

static void mouse_set_buttons(unsigned buttons, uint32_t now_ms) {
    const unsigned pressed = buttons & ~mouse_state.buttons;
    const unsigned released = mouse_state.buttons & ~buttons;
    if (!pressed && !released) return;
    mouse_state.buttons = buttons;

    if (now_ms - mouse_click_ms > DOUBLE_CLICK_MS) {
        mouse_click = kIdle;
        mouse_doubled = false;
    }
    if ((pressed & MOUSE_BUTTON_LEFT) && (mouse_click == kIdle || mouse_click == kReleased)) {
        mouse_doubled = mouse_click == kReleased;
        mouse_click = mouse_doubled ? kDoubled : kPressed;
        mouse_click_ms = now_ms;
    } else if ((released & MOUSE_BUTTON_LEFT) && mouse_click == kPressed) {
        mouse_click = kReleased;
        mouse_click_ms = now_ms;
    }

    interrupt_fire(kInterruptMouseAny);
    if (pressed & MOUSE_BUTTON_LEFT) interrupt_fire(kInterruptMouseLeftDown);
    if (pressed & MOUSE_BUTTON_RIGHT) interrupt_fire(kInterruptMouseRightDown);
    if (released & MOUSE_BUTTON_LEFT) interrupt_fire(kInterruptMouseLeftUp);
    pointer_update();
}

static void mouse_set_position(MmSurfaceId window, int x, int y) {
    mouse_state.window = window;
    const MmSurface *surface = &graphics_surfaces[window];
    int w = 0, h = 0;
    SDL_GetWindowSize((SDL_Window *) surface->window, &w, &h);
    if (w <= 0 || h <= 0) return;
    if (mouse_warp.pending) {
        // A window smaller than its pixels cannot name each of them.
        mouse_warp.pending = false;
        if (x == mouse_warp.x && y == mouse_warp.y) return;
    }
    // A button held keeps the mouse beyond the edge of the window.
    mouse_state.x = max(0, min(surface->width - 1, x * surface->width / w));
    mouse_state.y = max(0, min(surface->height - 1, y * surface->height / h));
}

void mouse_on_motion(MmSurfaceId window, int x, int y, unsigned buttons) {
    mouse_set_position(window, x, y);
    // A release that never came, the window having gone in between.
    if (mouse_state.buttons & ~buttons) {
        mouse_set_buttons(mouse_state.buttons & buttons, SDL_GetTicks());
    }
}

void mouse_on_button(MmSurfaceId window, int x, int y, unsigned button, bool down,
                     uint32_t now_ms) {
    mouse_set_position(window, x, y);
    mouse_set_buttons(down ? mouse_state.buttons | button : mouse_state.buttons & ~button, now_ms);
}

void mouse_on_wheel(int clicks) {
    mouse_state.wheel += clicks;
}

void mouse_window_closed(MmSurfaceId window) {
    if (window != mouse_state.window) return;
    mouse_state.window = GRAPHICS_NONE;
    mouse_set_buttons(0, SDL_GetTicks());
    memset(mouse_fingers, 0, sizeof(mouse_fingers));
    pointer_fingers_changed();
}

void mouse_on_finger(int64_t finger_id, int x, int y, bool down) {
    // A finger keeps its number while it stays down.
    int n = 0;
    while (n < MOUSE_MAX_FINGERS && !(mouse_fingers[n].down && mouse_finger_ids[n] == finger_id)) n++;
    if (n == MOUSE_MAX_FINGERS) {
        if (!down) return;
        n = 0;
        while (n < MOUSE_MAX_FINGERS && mouse_fingers[n].down) n++;
        if (n == MOUSE_MAX_FINGERS) return;
        mouse_finger_ids[n] = finger_id;
    }
    const bool moved_only = down && mouse_fingers[n].down;
    // The gesture of two fingers ends where they were last.
    if (!down) pointer_fingers_lifting(n);
    mouse_fingers[n] = (MouseFinger) { down, x, y };
    if (!moved_only) pointer_fingers_changed();
}
