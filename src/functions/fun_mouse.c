/*-*****************************************************************************

MMBasic for Linux (MMB4L)

fun_mouse.c

Copyright 2021-2025 Geoff Graham, Peter Mather and Thomas Hugo Williams.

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

#include "../common/error.h"
#include "../common/gui.h"
#include "../common/mmb4l.h"
#include "../common/mouse.h"
#include "../common/pointer.h"
#include "../common/utility.h"
#include "fun_mouse.h"

/** MM.MOUSE: the channel of the mouse. */
void fun_mm_mouse(void) {
    iret = MOUSE_CHANNEL;
    targ = T_INT;
}

/** The selectors MMB4W's MOUSE( has beside the CMM2's, or in place of them. */
static bool mouse_value_mmb4w(const char *what, const char *scale) {
    if (checkstring(what, "M")) {
        iret = (mouse_state.buttons & MOUSE_BUTTON_MIDDLE) != 0;
    } else if (checkstring(what, "W")) {
        // Windows counts 120 for a notch, and MMB4W passes that on.
        const MMINTEGER divisor = scale ? getint(scale, 1, 100) : 1;  // first: a FUNCTION in it can read the wheel
        iret = mouse_state.wheel * INT64_C(120) / divisor;
        targ = T_INT;  // after the arguments: working one out as a float changes it
        mouse_state.wheel = 0;
    } else {
        return false;
    }
    return true;
}

/** MOUSE(what [, channel]): the CMM2's. Any channel is the mouse. */
void fun_mouse(void) {
    getargs(&ep, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ERROR_SYNTAX;
    targ = T_INT;
    const char *what = argv[0];
    if (mmb_features.gamepad_type == kGamepadTypeMmb4w) {
        if (mouse_value_mmb4w(what, argc == 3 ? argv[2] : NULL)) return;
        const bool is_position = checkstring(what, "X") || checkstring(what, "Y");
        if (argc == 1 && !is_position && pointer_value(what)) return;
    }
    if (argc == 3) (void) getint(argv[2], 0, 3);
    targ = T_INT;
    if (checkstring(what, "X")) {
        iret = mouse_state.x;
    } else if (checkstring(what, "Y")) {
        iret = mouse_state.y;
    } else if (checkstring(what, "L")) {
        iret = (mouse_state.buttons & MOUSE_BUTTON_LEFT) != 0;
    } else if (checkstring(what, "R")) {
        iret = (mouse_state.buttons & MOUSE_BUTTON_RIGHT) != 0;
    } else if (checkstring(what, "W")) {
        iret = (mouse_state.buttons & MOUSE_BUTTON_MIDDLE) != 0;
    } else if (checkstring(what, "D")) {
        iret = mouse_double_click();
    } else if (checkstring(what, "S")) {
        iret = mouse_state.wheel;
    } else if (checkstring(what, "Z")) {
        iret = mouse_state.wheel;
        mouse_state.wheel = 0;
    } else if (checkstring(what, "T")) {
        iret = 0;  // the type of a PS/2 mouse
    } else {
        ERROR_SYNTAX;
    }
}

MmResult fun_device_mouse(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) return kSyntax;
    (void) getint(argv[0], 0, 4);
    targ = T_INT;
    const char *what = argv[2];
    if (checkstring(what, "X")) {
        iret = mouse_state.x;
    } else if (checkstring(what, "Y")) {
        iret = mouse_state.y;
    } else if (checkstring(what, "L")) {
        iret = (mouse_state.buttons & MOUSE_BUTTON_LEFT) != 0;
    } else if (checkstring(what, "R")) {
        iret = (mouse_state.buttons & MOUSE_BUTTON_RIGHT) != 0;
    } else if (checkstring(what, "M")) {
        iret = (mouse_state.buttons & MOUSE_BUTTON_MIDDLE) != 0;
    } else if (checkstring(what, "W")) {
        iret = mouse_state.wheel;
    } else if (checkstring(what, "B")) {
        iret = mouse_state.buttons;
    } else if (checkstring(what, "D")) {
        iret = mouse_double_click();
    } else if (checkstring(what, "T")) {
        iret = 0;
    } else {
        return kSyntax;
    }
    return kOk;
}

bool pointer_value(const char *what) {
    const bool down = pointer_is_down();
    int x, y;
    if (mouse_state.buttons & MOUSE_BUTTON_LEFT) {
        x = mouse_state.x;
        y = mouse_state.y;
    } else {
        pointer_position(&x, &y);
    }
    if (checkstring(what, "X")) {
        iret = down ? x : -1;
    } else if (checkstring(what, "Y")) {
        iret = down ? y : -1;
    } else if (checkstring(what, "DOWN")) {
        iret = down;
    } else if (checkstring(what, "UP")) {
        iret = !down;
    } else if (checkstring(what, "LASTX")) {
        iret = pointer_events.last_x;
    } else if (checkstring(what, "LASTY")) {
        iret = pointer_events.last_y;
    } else if (checkstring(what, "REF")) {
        iret = gui_ref;
    } else if (checkstring(what, "LASTREF")) {
        iret = gui_last_ref;
    } else {
        return false;
    }
    return true;
}

/** CLICK(what) */
void fun_click(void) {
    targ = T_INT;
    if (!pointer_value(ep)) ERROR_SYNTAX;
}

/** A finger's x or y, -1 if it is not down; how many are down for finger 0. */
static int touch_finger(int n, bool y) {
    if (n == 0) {
        int count = 0;
        for (int i = 0; i < MOUSE_MAX_FINGERS; ++i) count += mouse_fingers[i].down;
        return count;
    }
    const MouseFinger *finger = &mouse_fingers[n - 1];
    return finger->down ? (y ? finger->y : finger->x) : -1;
}

/** Whether 'event' is 'code', and then it is over. */
static int touch_take(int *event, int code) {
    if (*event != code) return 0;
    *event = 0;
    return 1;
}

static int touch_take_any(int *event) {
    const int code = *event;
    *event = 0;
    return code;
}

static int touch_take_flag(bool *event) {
    const bool was = *event;
    *event = false;
    return was;
}

/** TOUCH(what): CLICK()'s, the fingers of a touch screen and the gestures, each read once. */
void fun_touch(void) {
    PointerEvents *e = &pointer_events;
    const char *p;
    targ = T_INT;
    if (pointer_value(ep)) {
        // Nothing more to do.
    } else if (checkstring(ep, "X2")) {
        iret = touch_finger(2, false);
    } else if (checkstring(ep, "Y2")) {
        iret = touch_finger(2, true);
    } else if ((p = checkstring(ep, "XN"))) {
        iret = touch_finger(getint(p, 0, MOUSE_MAX_FINGERS), false);
        targ = T_INT;
    } else if ((p = checkstring(ep, "YN"))) {
        iret = touch_finger(getint(p, 0, MOUSE_MAX_FINGERS), true);
        targ = T_INT;
    } else if (checkstring(ep, "SWIPE")) {
        iret = touch_take_any(&e->swipe);
    } else if (checkstring(ep, "SWL")) {
        iret = touch_take(&e->swipe, 1);
    } else if (checkstring(ep, "SWR")) {
        iret = touch_take(&e->swipe, 2);
    } else if (checkstring(ep, "SWU")) {
        iret = touch_take(&e->swipe, 3);
    } else if (checkstring(ep, "SWD")) {
        iret = touch_take(&e->swipe, 4);
    } else if (checkstring(ep, "TAP")) {
        iret = touch_take_flag(&e->tap);
    } else if (checkstring(ep, "DTAP")) {
        iret = touch_take_flag(&e->double_tap);
    } else if (checkstring(ep, "HOLD")) {
        iret = touch_take_flag(&e->hold);
    } else if (checkstring(ep, "PINCH")) {
        iret = touch_take_any(&e->pinch);
    } else if (checkstring(ep, "EXPAND")) {
        iret = touch_take(&e->pinch, 1);
    } else if (checkstring(ep, "CONTRACT")) {
        iret = touch_take(&e->pinch, 2);
    } else if (checkstring(ep, "ROTATE")) {
        iret = touch_take_any(&e->rotate);
    } else if (checkstring(ep, "CW")) {
        iret = touch_take(&e->rotate, 1);
    } else if (checkstring(ep, "CCW")) {
        iret = touch_take(&e->rotate, 2);
    } else if (checkstring(ep, "TTAP")) {
        iret = touch_take_flag(&e->two_tap);
    } else {
        ERROR_SYNTAX;
    }
}
