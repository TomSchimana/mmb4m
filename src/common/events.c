/*-*****************************************************************************

MMBasic for Linux (MMB4L)

events.c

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

#include <signal.h>
#include <stdbool.h>

#include <SDL.h>

#include "console.h"
#include "error.h"
#include "events.h"
#include "gamepad.h"
#include "graphics.h"
#include "interrupt.h"
#include "keyboard.h"
#include "logger.h"
#include "mouse.h"
#include "utility.h"

// Defined in "core/MMBasic.c"
extern const char *CurrentLinePtr;
extern SDL_atomic_t MMAbort;

static bool events_initialised = false;
volatile sig_atomic_t events_quit = 0;

static MmResult events_api_error() {
    const char* emsg = SDL_GetError();
    if (!emsg) emsg = "none";
    return mmresult_ex(kEventsApiError, "Events error: %s", emsg);
}

// When the last CLOSE of a window came. SDL sends an SDL_QUIT of its own right after that of the
// last window, in the same call.
static uint32_t events_close_time = 0;
#define EVENTS_QUIT_AFTER_CLOSE_MS  20

static void events_on_sigterm(int signo) {
    (void) signo;
    events_quit = 1;
}

MmResult events_init() {
    if (events_initialised) return kOk;
    if (SDL_Init(SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_VIDEO) < 0) {
        return events_api_error();
    }
    SDL_StartTextInput();
    // SDL makes an SDL_QUIT of it, as of Cmd-Q, and SIGTERM no longer ended MMBasic.
    signal(SIGTERM, events_on_sigterm);
    events_initialised = true;
    return kOk;
}

/** The buttons as the CMM2 and the PicoMite number them, from SDL's bits. */
static unsigned events_mouse_buttons(uint32_t state) {
    return ((state & SDL_BUTTON_LMASK) ? MOUSE_BUTTON_LEFT : 0)
            | ((state & SDL_BUTTON_RMASK) ? MOUSE_BUTTON_RIGHT : 0)
            | ((state & SDL_BUTTON_MMASK) ? MOUSE_BUTTON_MIDDLE : 0)
            | ((state & SDL_BUTTON_X1MASK) ? 0x08 : 0) | ((state & SDL_BUTTON_X2MASK) ? 0x10 : 0);
}

/** A window's close button, and Cmd-Q for each window. */
static void events_window_close(const SDL_WindowEvent *event) {
    events_close_time = event->timestamp;
    if (CurrentLinePtr) {
        interrupt_fire_window_event((SDL_WindowEvent *) event);
        return;
    }
    const MmSurfaceId window_id = graphics_find_window(event->windowID);
    if (window_id == -1) ON_FAILURE_ERROR(INTERNAL_FAULT);
    ON_FAILURE_ERROR(graphics_surface_destroy(&graphics_surfaces[window_id]));
}

/** Cmd-Q, or Quit in the Dock: every window is closed as by its close button. */
static void events_on_quit(const SDL_QuitEvent *quit) {
    if (events_close_time && quit->timestamp - events_close_time < EVENTS_QUIT_AFTER_CLOSE_MS) return;
    for (MmSurfaceId id = 0; id <= GRAPHICS_MAX_ID; ++id) {
        if (graphics_surfaces[id].type != kGraphicsWindow) continue;
        SDL_WindowEvent close = { 0 };
        close.type = SDL_WINDOWEVENT;
        close.timestamp = quit->timestamp;
        close.windowID = SDL_GetWindowID(graphics_surfaces[id].window);
        close.event = SDL_WINDOWEVENT_CLOSE;
        events_window_close(&close);
    }
}

/** A finger on a touch screen; SDL reports the first one as the mouse too. */
static void events_finger(const SDL_TouchFingerEvent *event, bool down) {
    const SDL_TouchDeviceType type = SDL_GetTouchDeviceType(event->touchId);
    if (type == SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE || type == SDL_TOUCH_DEVICE_INDIRECT_RELATIVE) {
        return;  // a touchpad
    }
    const MmSurface *screen = mouse_screen();
    if (!screen) return;
    mouse_on_finger(event->fingerId, (int) (event->x * (float) (screen->width - 1) + 0.5f),
                    (int) (event->y * (float) (screen->height - 1) + 0.5f), down);
}

#define POLL_MS  8

void events_pump() {
    if (!events_initialised) return;

    // Only poll SDL events every POLL_MS to reduce overhead.
    static uint32_t next_poll = 0;
    uint32_t now = SDL_GetTicks();  // TODO: update to SDL_GetTicks64
    if (now < next_poll) return;
    next_poll += POLL_MS;
    if (next_poll < now) next_poll = now + POLL_MS;  // too far behind, reset

    SDL_Event event;
    if (events_quit) SDL_AtomicSet(&MMAbort, true);  // again, if SQL or GIT has taken it
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_CONTROLLERAXISMOTION:
                // LOG_DEBUG("Controller axis: device idx: %d, axis: %d, value: %d\n",
                //           event.caxis.which, event.caxis.axis, event.caxis.value);
                ON_FAILURE_ERROR(gamepad_on_analog(event.caxis.which, event.caxis.axis,
                                                   event.caxis.value));
                break;

            case SDL_CONTROLLERBUTTONDOWN:
                ON_FAILURE_ERROR(gamepad_on_button_down(event.cbutton.which, event.cbutton.button));
                break;

            case SDL_CONTROLLERBUTTONUP:
                ON_FAILURE_ERROR(gamepad_on_button_up(event.cbutton.which, event.cbutton.button));
                break;

            case SDL_CONTROLLERDEVICEADDED:
                // LOG_DEBUG("Controller added, device idx: %d\n", event.cdevice.which);
                break;

            case SDL_CONTROLLERDEVICEREMOVED:
                // LOG_DEBUG("Controller removed, instance id: %d\n", event.cdevice.which);
                break;

            case SDL_FINGERDOWN:
            case SDL_FINGERMOTION:
                events_finger(&event.tfinger, true);
                break;

            case SDL_FINGERUP:
                events_finger(&event.tfinger, false);
                break;

            case SDL_KEYDOWN:
                // LOG_DEBUG("event: KEYDOWN");
                ON_FAILURE_ERROR(keyboard_key_down(&event.key.keysym));
                break;

            case SDL_KEYUP:
                // LOG_DEBUG("event: KEYUP");
                ON_FAILURE_ERROR(keyboard_key_up(&event.key.keysym));
                break;

            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP: {
                const MmSurfaceId window_id = graphics_find_window(event.button.windowID);
                if (window_id == -1) break;
                mouse_on_button(window_id, event.button.x, event.button.y,
                                events_mouse_buttons(SDL_BUTTON(event.button.button)),
                                event.type == SDL_MOUSEBUTTONDOWN, event.button.timestamp);
                break;
            }

            case SDL_MOUSEMOTION: {
                const MmSurfaceId window_id = graphics_find_window(event.motion.windowID);
                if (window_id == -1) break;
                mouse_on_motion(window_id, event.motion.x, event.motion.y,
                                events_mouse_buttons(event.motion.state));
                break;
            }

            case SDL_MOUSEWHEEL:
                mouse_on_wheel(event.wheel.y);
                break;

            case SDL_QUIT:
                events_on_quit(&event.quit);
                break;

            case SDL_TEXTINPUT:
                keyboard_text_input(event.text.text);
                break;

            case SDL_WINDOWEVENT:
                switch (event.window.event) {
                    case SDL_WINDOWEVENT_CLOSE:
                        events_window_close(&event.window);
                        break;

                    case SDL_WINDOWEVENT_FOCUS_GAINED:
                    case SDL_WINDOWEVENT_FOCUS_LOST:
                    case SDL_WINDOWEVENT_MINIMIZED:
                    case SDL_WINDOWEVENT_MAXIMIZED:
                    case SDL_WINDOWEVENT_RESTORED:
                        if (CurrentLinePtr) interrupt_fire_window_event(&event.window);
                        break;

                    case SDL_WINDOWEVENT_EXPOSED:
                    case SDL_WINDOWEVENT_SHOWN: {
                        MmSurfaceId window_id = graphics_find_window(event.window.windowID);
                        if (window_id == -1) ON_FAILURE_ERROR(INTERNAL_FAULT);
                        graphics_surfaces[window_id].dirty = true;
                    }

                    default:
                        break;
                }
                break;

            default:
                break;
        }
    }
}
