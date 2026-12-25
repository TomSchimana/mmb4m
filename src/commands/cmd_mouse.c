/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_mouse.c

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

#include "../common/interrupt.h"
#include "../common/mmb4l.h"
#include "../common/mouse.h"
#include "../common/utility.h"
#include "cmd_mouse.h"

static void mouse_interrupt(InterruptType type, const char *routine) {
    if (*routine) interrupt_enable(type, GetIntAddress(routine));
}

static void mouse_interrupts_off(void) {
    interrupt_disable(kInterruptMouseLeftDown);
    interrupt_disable(kInterruptMouseRightDown);
    interrupt_disable(kInterruptMouseLeftUp);
}

/**
 * CONTROLLER MOUSE OPEN [channel] [, left] [, right] [, sensitivity] [, left_up]
 *
 * As with the CMM2's USB mouse any channel is the mouse, and only its interrupts are set.
 */
static MmResult mouse_open_cmm2(const char *p) {
    getargs(&p, 9, DELIM_COMMA);
    if (has_arg(0)) (void) getint(argv[0], 0, 3);
    if (has_arg(6)) (void) getint(argv[6], 0, 10);
    if (has_arg(2)) mouse_interrupt(kInterruptMouseLeftDown, argv[2]);
    if (has_arg(4)) mouse_interrupt(kInterruptMouseRightDown, argv[4]);
    if (has_arg(8)) mouse_interrupt(kInterruptMouseLeftUp, argv[8]);
    return kOk;
}

/** MOUSE OPEN channel, clock_pin, data_pin: the PicoMite's PS/2 mouse, here always open. */
static MmResult mouse_open_picomite(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) return kSyntax;
    (void) getint(argv[0], MOUSE_CHANNEL, MOUSE_CHANNEL);
    return kOk;
}

/** MOUSE INTERRUPT ENABLE channel, routine: any button. */
static MmResult mouse_interrupt_enable(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) return kSyntax;
    (void) getint(argv[0], 0, 4);
    mouse_interrupt(kInterruptMouseAny, argv[2]);
    return kOk;
}

/** MOUSE INTERRUPT DISABLE channel */
static MmResult mouse_interrupt_disable(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) return kSyntax;
    (void) getint(argv[0], 0, 4);
    interrupt_disable(kInterruptMouseAny);
    return kOk;
}

/** MOUSE SET channel, x, y [, wheel] */
static MmResult mouse_set(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 5 && argc != 7) return kSyntax;
    (void) getint(argv[0], 0, 4);
    const MmSurface *screen = mouse_write_screen();
    const int x = getint(argv[2], 0, (screen ? screen->width : WINDOW_MAX_WIDTH) - 1);
    const int y = getint(argv[4], 0, (screen ? screen->height : WINDOW_MAX_HEIGHT) - 1);
    if (argc == 7) mouse_state.wheel = getint(argv[6], -1000000, 1000000);
    mouse_move_to(screen, x, y);
    return kOk;
}

/** What MOUSE and DEVICE MOUSE share. */
static MmResult mouse_command(const char *cmd) {
    const char *p;
    if ((p = checkstring(cmd, "INTERRUPT ENABLE"))) return mouse_interrupt_enable(p);
    if ((p = checkstring(cmd, "INTERRUPT DISABLE"))) return mouse_interrupt_disable(p);
    if ((p = checkstring(cmd, "SET"))) return mouse_set(p);
    ERROR_UNKNOWN_SUBCOMMAND("MOUSE");
    return kSyntax;
}

/** MMB4W's MOUSE left_down [, right_down] [, left_up] */
static MmResult mouse_mmb4w(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc == 0) return kSyntax;
    if (has_arg(0)) mouse_interrupt(kInterruptMouseLeftDown, argv[0]);
    if (has_arg(2)) mouse_interrupt(kInterruptMouseRightDown, argv[2]);
    if (has_arg(4)) mouse_interrupt(kInterruptMouseLeftUp, argv[4]);
    return kOk;
}

void cmd_mouse(void) {
    MmResult result = kOk;
    const char *p;
    const bool mmb4w = mmb_features.gamepad_type == kGamepadTypeMmb4w;
    if ((p = checkstring(cmdline, "OPEN"))) {
        result = mouse_open_picomite(p);
    } else if ((p = checkstring(cmdline, "CLOSE"))) {
        getargs(&p, 1, DELIM_COMMA);
        if (argc) (void) getint(argv[0], MOUSE_CHANNEL, MOUSE_CHANNEL);
        if (mmb4w) mouse_interrupts_off();
    } else if (mmb4w && !checkstring(cmdline, "INTERRUPT ENABLE")
            && !checkstring(cmdline, "INTERRUPT DISABLE") && !checkstring(cmdline, "SET")) {
        result = mouse_mmb4w(cmdline);
    } else {
        result = mouse_command(cmdline);
    }
    ON_FAILURE_ERROR(result);
}

MmResult cmd_device_mouse(const char *cmd) {
    const char *p;
    const bool pins = mmb_features.has_cmd_framebuffer
            && mmb_features.graphics_type != kGraphicsTypeMmb4l;
    if ((p = checkstring(cmd, "OPEN"))) {
        return pins ? mouse_open_picomite(p) : mouse_open_cmm2(p);
    }
    if ((p = checkstring(cmd, "CLOSE"))) {
        getargs(&p, 1, DELIM_COMMA);
        if (argc) (void) getint(argv[0], 0, 3);
        mouse_interrupts_off();
        return kOk;
    }
    return mouse_command(cmd);
}
