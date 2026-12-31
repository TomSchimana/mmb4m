/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_gui_cursor.c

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

#include "../common/interrupt.h"
#include "../common/mmb4l.h"
#include "../common/mmtime.h"
#include "../common/mouse.h"
#include "../common/pointer.h"
#include "../common/utility.h"
#include "../core/thread.h"
#include "cmd_mouse.h"

/** The size of the pointer's window; without one yet any point will do. */
static void cursor_screen_size(const MmSurface *screen, int *width, int *height) {
    *width = screen ? screen->width : WINDOW_MAX_WIDTH;
    *height = screen ? screen->height : WINDOW_MAX_HEIGHT;
}

/** ON [shape [, x, y [, colour]]] */
static MmResult cursor_on(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc && argc != 1 && argc != 5 && argc != 7) return kSyntax;
    const int shape = has_arg(0)
            ? getint(argv[0], 0, pointer_is_loaded() ? POINTER_LOADED : POINTER_CROSS)
            : pointer_shape();
    const MMINTEGER to_x = argc >= 5 ? getinteger(argv[2]) : 0, to_y = argc >= 5 ? getinteger(argv[4]) : 0;
    const MmGraphicsColour colour = argc == 7 ? graphics_get_colour(argv[6], RGB_BLACK) : 0;
    // The screen now: a FUNCTION in an argument can change it.
    const MmSurface *screen = mouse_write_screen();
    if (!screen) return kGraphicsInvalidWriteSurface;
    int width, height;
    cursor_screen_size(screen, &width, &height);
    if (argc >= 5) {
        int_check(to_x, 0, width - 1);
        int_check(to_y, 0, height - 1);
    }
    const int x = argc >= 5 ? (int) to_x : width / 2;
    const int y = argc >= 5 ? (int) to_y : height / 2;
    if (argc == 7) pointer_colour(colour);
    pointer_on(shape, x, y);
    if (argc < 5) mouse_move_to(screen, x, y);  // a known place to start from
    return kOk;
}

/** GUI CURSOR ON | OFF | HIDE | SHOW | COLOUR | LOAD | LINK MOUSE | UNLINK MOUSE | x, y */
MmResult cmd_gui_cursor(const char *cmd) {
    const char *p;
    if ((p = checkstring(cmd, "ON"))) {
        return cursor_on(p);
    } else if (checkstring(cmd, "OFF")) {
        pointer_off();
    } else if (checkstring(cmd, "HIDE")) {
        pointer_hide(true);
    } else if (checkstring(cmd, "SHOW")) {
        pointer_hide(false);
    } else if ((p = checkstring(cmd, "COLOUR")) || (p = checkstring(cmd, "COLOR"))) {
        pointer_colour(graphics_get_colour(p, RGB_BLACK));
    } else if ((p = checkstring(cmd, "LOAD"))) {
        getargs(&p, 1, DELIM_COMMA);
        if (argc != 1) return kSyntax;
        return pointer_load(getCstring(argv[0]));
    } else if (checkstring(cmd, "LINK MOUSE")) {
        pointer_link(true);
    } else if (checkstring(cmd, "UNLINK MOUSE")) {
        pointer_link(false);
    } else {
        int width, height;
        cursor_screen_size(pointer_screen(), &width, &height);
        getargs(&cmd, 3, DELIM_COMMA);
        if (argc != 3) return kSyntax;
        const int x = getint(argv[0], 0, width - 1);
        const int y = getint(argv[2], 0, height - 1);
        pointer_move_to(x, y);
    }
    return kOk;
}

/** Presses at the pointer; the mouse is there then, the computer's own pointer stays. */
static void click_down(void) {
    int x, y;
    pointer_position(&x, &y);
    mouse_set_point(pointer_screen(), x, y);
    pointer_click(true);
}

/**
 * GUI CLICK [x, y] | DOWN | UP
 *
 * The click is a press of 50 ms and a pause of 80 ms, as on the PicoMite. An interrupt routine it
 * calls runs before it is over: the statement stops for it and goes on after it, as PAUSE does.
 */
MmResult cmd_gui_click(const char *cmd) {
    static enum { kNew, kPress, kRelease } phase = kNew;
    static int64_t until_ns = 0;
    static const char *interrupted = NULL;  // the copy of the statement that goes on

    thread_main_only();
    thread_resume_statement();
    if (interrupt_running()) {
        return mmresult_ex(kError, "GUI CLICK / DOWN / UP cannot be used in an interrupt routine");
    }
    if (!interrupted || cmd < interrupted || cmd > interrupted + strlen(interrupted)) phase = kNew;
    interrupted = NULL;

    if (checkstring(cmd, "DOWN")) {
        click_down();
        return kOk;
    } else if (checkstring(cmd, "UP")) {
        pointer_click(false);
        return kOk;
    }

    if (phase == kNew) {
        int width, height;
        cursor_screen_size(pointer_screen(), &width, &height);
        getargs(&cmd, 3, DELIM_COMMA);
        if (argc != 0 && argc != 3) return kSyntax;
        if (argc == 3) {
            const int x = getint(argv[0], 0, width - 1);
            const int y = getint(argv[2], 0, height - 1);
            pointer_move_to(x, y);
        }
    }

    const char *statement = thread_keep_statement();
    while (true) {
        if (phase == kNew) {
            click_down();
            phase = kPress;
            until_ns = mmtime_now_ns() + MILLISECONDS_TO_NANOSECONDS(50);
        } else if (mmtime_now_ns() >= until_ns) {
            if (phase == kRelease) break;
            pointer_click(false);
            phase = kRelease;
            until_ns = mmtime_now_ns() + MILLISECONDS_TO_NANOSECONDS(80);
        }
        perform_background_tasks();
        if (interrupt_check()) {
            interrupt_return_to(statement);
            interrupted = statement;
            return kOk;
        }
        thread_sleep(until_ns);
        mmtime_sleep_ns(MICROSECONDS_TO_NANOSECONDS(500));
    }
    phase = kNew;
    return kOk;
}
